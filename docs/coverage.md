# Requirement and implementation coverage

The [P7 inventory](reports/P7.md) connects every allocated entry and
manual key to its caller, test, retained observation or specific gap. See
[actions and motion](reports/P7_effects.md), [CANopen services](reports/P7_services.md)
and [homing and I/O](reports/P7_io.md). These are scoped observations on
two CL86-C drives with firmware `0200`. Other products need separate evidence.

The [combined P6 review](reports/P6.md#09) checks boot-up during input
restoration, retirement of old homing parameters before the trigger and
the timing and identity of a separate stop. These checks add no device
capability or hardware qualification.

The [RPDO2 trial](sync.md#target-only-experiment) confirmed the map and
showed the last of two markers in 607A before SYNC. A [camera comparison](bench/20261217-pair/README.md) measured about
0.23 s between independently commanded starts. Synchronized starts,
their skew and remote withdrawal remain open. The separate
[RPDO4 trial](sync.md#shutdown-trial) uses `prepareRpdoShutdownTrial`
and `rpdo shutdown` to test 0006 on a released drive.
[Node 1 changed status before another SYNC](bench/20261216-sync/README.md).

[Prompt 61](reports/prompt_61.md#standalone-s0-read) separates the tested S2
upload of the raw persistence word from the [physical save and restore
trials](bench/20261210-attended/README.md). The [standalone hardware reads](bench/20261216-targets/README.md#persistence)
returned 2 on node 1 and 0 on node 2 before the heartbeat change. The
[consumer checks](reports/P8.md#10) cover the standalone native preview, the
passive and opt-in ESP-IDF builds, and startup with synthetic SDK replies.
The opt-in mode read still needs a board run.
The [isolated TWAI guard regression](reports/P8.md#11) exercises ambiguous
emergency evidence at owner handoff and deferred SDK submission, peer service
and both best-effort stop outcomes with host fakes. The [two-axis example](reports/P8.md#12)
checks the same boundaries on its command path and exercises record admission,
peer dispatch and reacquisition through the installed package.
The [step 28 host audit](reports/residual_software_audit.md#28) adds
interrupted PDO restoration and delayed-copy decoder coverage and records
the fresh passive, opt-in and two-axis compile-only images.

[Prompt 68](reports/prompt_68.md) covers the common one-axis example, retained runtime commands,
urgent stop and recovery, queue measurements, headless job steps and console integration. Its
report distinguishes fake transport, firmware builds and individual S2 observations. The fake
drive exercises input and standstill waits over ordinary uploads, frozen group membership and
wired-stop result delivery under output pressure.

[Prompt 73](reports/prompt_73.md) records the binding timeout, optional move and home deadlines, per-kind
age guards and qualified TPDO decision coverage. Specimen TPDO1 lacks 2100 and 606C, so this fixture uses
the ordinary SDO path. The default EDS map and an observed SYNC cannot qualify an incomplete report.

[Prompt 72](reports/prompt_72.md) adds CL86-C command pulse admission, a guarded release
after a definitely unsent final enable word, and per-axis reporting of the measured enable-fault
signature. The two-node regression ran on 5 December. In
[10 December run 212](bench/20261210-attended/README.md) the guard
issued `0000` 65.7 ms after word 7. The release operation succeeded.
The enable remained uncertain and the camera recorded −15.5° of travel.

[Prompt 54](reports/prompt_54.md) missed its first sustained 10 ms cutoff
after 42,988 slots. [Prompt 56](reports/prompt_56.md#sync-10-ms-30-minutes)
and [8 December run 033](bench/20261208-attended/README.md) later
completed 30 minutes at that period. Counts leave Q27 and Q28 open.
The November interrupted sessions retain their own uncertain outcomes.

[Prompt52](reports/prompt_52.md) adds gated change APIs, retained replacement
relations, shared console paths and bounded experiments. The operations map
now covers their direct API and real-owner tests; no Q22-Q26 firmware
qualification is inferred from those tests. The [December trials](reports/prompt_52.md#ramp-changes-with-a-new-set-point) included a new set-point on one specimen.

[Prompt50](reports/prompt_50.md) reviews the whole candidate scope and corrects
README shell consumption and evidence summaries. The four standalone reads missing at that review had separate owners. Prompt 33
covers signed `607A` and [P1](reports/P1.md) adds signed `605D`. [P5](reports/P5.md) adds reviewed U16 reads of `2301` and `2302`. No inherited Partial row becomes Complete through this review.

[Prompt49](reports/prompt_49.md) audits user documentation, public descriptor
layout and package boundaries. Metadata ownership remains in the ledger;
`ownerPrompt` is removed from installed types. Typed operation coverage and all
source/physical gates are unchanged. The [candidate notes](releases/0.1.0.md)
record migration and distinct host, firmware and physical scope.

[Prompt 48](reports/prompt_48.md) recorded finite two-node read load and
checked the summary against actual results. [Prompt 47](reports/prompt_47.md)
recorded finite experimental velocity and stop checks on the November S2 image.
Later [camera observations](bench/20261209-attended/README.md) and
[restart tests](bench/20261210-attended/README.md) extend evidence for the
two specimens. Other models require their own qualification.

[Prompt 46](reports/prompt_46.md) added [independent installed consumers](fieldcore_handoff.md),
production C1–C11 contrasts and native/API/CLI/Python reconciliation. Its
15 November 2026 snapshot counted 191 public overloads, 192 typed reads,
15 conditional settings and 22 conditional manual workflows.

On 28 December 2026, `python scripts/check_lichuan_operations.py`
reported 282 public overloads in 35 families, 202 EDS entries and 53 manual
obligations. The ledger records 196 implemented reads, 15 conditional settings
and 23 manual workflows. The separate host-test counts match these claims.
Hardware qualification remains zero for reads, settings, EDS workflows and
manual workflows separately.
The current schema rejects workflow promotion even with a capture link.
The 92 blocked `setting_or_workflow` rows overlap action coverage. A specific
operation can own a write while the general setter remains unavailable.
See the [generated coverage](reference/lichuan_generated.md) for individual
fields. The [operation map](reference/lichuan_operations.json) links public
calls to tests. Its owner index groups the manual workflows and grants no
additional per-object coverage.


Prompt45's [integration audit](reports/prompt_45.md) connects concrete native and
Python regressions to every assigned failure scenario. It covers unresolved
move/stop evidence, cross-node pressure, queued and remote old-map samples, retained
results and interrupted host evidence. Supported settings and TPDO1 operations
run through the real fake owner; broader remapping and firmware gates stay with
their original prompts. No new physical capability is qualified.

Prompt42 connects finite position/angle, velocity, homing and explicit actions to
one shared console and the existing axis session. Independent retained stop results,
explicit host motion intent and bounded stop admission preserve uncertainty under
console pressure. The [CLI contract](cli_contract.md#finite-motion-and-actions-prompt-42)
records working grammar and native qualification gates. No hardware ran in this stage.

Prompt 39 added the typed U16 read of `2300` (192 read shapes at that stage), conditional
`prepareSave`/`prepareFactoryRestore` and explicit `verifyPersistence`. Native
command outcomes remain immutable while independent readback can report survival
of three fields after an externally evidenced power cycle. Application
`captureConfiguration`/`prepareConfigurationRestore` reuses the existing settings
engine for `6081/6083/6084`, retaining partial effects without rollback or save.
See [report39](reports/prompt_39.md) and [commissioning](commissioning.md). Q15
keeps full persistence scope/rearm/restart/effects unqualified; Q20 still gates
the new upload. No new hardware qualification is claimed; prompt41 supplies the conditional CLI routes.

Prompt38 adds all 89 assigned PDO/2203 read rows (191 total read shapes) and one conditional heartbeat setting (14 conditional setting rows). Mandatory exact acquisition grants remain separate from confirmed channel serviceability. [Commissioning](commissioning.md#explicit-communication-commissioning) records the supported workflow and blocked node/route/bitrate/persistence scope. No new hardware qualification is claimed.

Prompt37 adds implemented-profile inventory, checked minimal probe projection,
explicit host selection and bounded passive/active discovery through the same
app/owner. Native and isolated package consumers exercise it; [commissioning](commissioning.md)
states the configured discovery-plan bound, unknown read effects, identity ambiguity
and retained quarantine. `DiscoveryPlan::CAPACITY` follows
`AdapterCapacity::DISCOVERY_TARGETS`: default min(channels, 2), configurable from
1 through the channel count and at most 28 targets per plan. Larger scans use
separate plans. See the [capacity contract](can_owner.md#capacity-set).
No physical discovery, unique model map or firmware qualification is added.

Prompt 36 adds conditional method-specific homing, separate mode-6 enable and
interrupt, and checked reference publication. The six assigned read rows are
implemented. [Manual native reconciliation](reports/prompt_36_coverage.md)
separates API/test/documentation coverage from physical qualification and lists
remaining earlier owned omissions. [Stage 07](reports/P6.md#boot-up-and-stop-evidence-review)
tests boot-up before home and HALT settlement and rejects contradictory
stop acknowledgements. [Homing gates](homing.md) remain closed by default.
No physical homing evidence was acquired.

Prompt 35 adds the conditional [finite velocity lifecycle](velocity.md), typed
raw `60FF` readback and mode3 DEC-8 owner stop integration. Host software and
firmware evidence remain separate: no new startup, reverse, zero-rate, mode-change
or physical-stop fact is established. [Prompt35 report](reports/prompt_35.md)
records executable software and the smallest remaining evidence obligations.


Prompt 34 adds `prepareMoveAngle`, `validateMoveAngle` and
`AxisSession::requestMoveAngle` to the implemented host motion scope. It uses
the same `MoveContext`, exact `preparePosition` and ordinary finite owner path;
`move_angle` checks wraps/ties/polarity, limits/quantization, exact large angles,
epoch/reference invalidation, stops and unknown trigger effects. The installed
`angle_preview` and C1 N5/abstract servo consumers are checked. This adds no
qualified physical angle, automatic scale or second production profile; prompt42 now supplies the conditional CLI route.

**As of the 2026-11-02 checkpoint.** The [NMT/TPDO checkpoint](reports/2026-11-02_nmt_pdo_checkpoint.md) adds fixed
TPDO1 configuration and addressed owner NMT to R11/R12/R13/R17/R20. Native
adversarial checks cover per-step failures and interval freshness; one node1
specimen completed the exact24-service experiment. Broader PDO/timers/SYNC,
broader persistence, sample provenance and Q20 remain open; prompt18 is Partial.
A user power cycle supplied both boot-up frames and subsequent26-field readback;
node1 reverted to producer0/map3 in that one cycle. Each node also completed a
30-field read-only readiness inventory; nonzero `607A`/`60FF` reads equal to EDS
defaults and mode0 do not close motion-admission or completion requirements.
The 2026-11-06 [PDO sessions](reports/2026-11-06_pdo_stream.md) later measured
the TPDO1 event timer and NMT transitions with bench tools only; the other open
items above are unchanged.

[Prompt 33](reports/prompt_33.md) adds checked native position-parameter arithmetic and owned target/axis/settings snapshots to R06/R13/R20. Packets 20 and 21 add the gated move lifecycles on one path: `prepareMoveAbsolute`, `prepareMoveRelative`, `nextMove`, `advanceMove` and `AxisSession::requestMove`/`requestMoveRelative`, with interruption tests through the real fake owner. The absolute move needs caller-supplied acceptance and completion evidence and refuses by default; every relative request is refused until a wire base is evidenced. The
application-local `position` experiment measured node 1's acceptance and completion signals for
the absolute move ([packet 19](reports/handoff_19_33/packet_19.md)). With them, the absolute
lifecycle first ran unattended on node 2 through the bench `move` route and succeeded with the same
bits (trial 121, [unattended report](reports/2026-11-03_unattended_bench.md)). It has since run on both nodes: 213 on node 2 and 413 on node 1, each ended by a planned quick stop at 30 rpm, and 705 and 706 on node 1 at 10 and 60 rpm. On 2026-11-04 node 1 measured the relative base `ACTUAL` (+200 from 104 with last target 600 ended at 304) and then ran the library's relative lifecycle to `SUCCEEDED` (411; again at 120 rpm in 708) ([2026-11-04](reports/2026-11-04_bench.md), [2026-11-05](reports/2026-11-05_motion_and_stress.md)). One firmware, judged from drive reports, no qualification; the remaining gates are in the [guide](position_parameters.md).

[Prompt 32](reports/prompt_32.md) adds conditional fault-clear and zero-only
device-position actions to R06/R13/R20. Ordered command terminals, original
errors and new observations remain independent. Counter effects withdraw
coordinates and old targets before possible trigger TX; no new origin/home is
inferred. The [guide](fault_reference_actions.md) keeps other reset routes,
fault classes and physical/internal-counter qualification explicitly open.
Packets 17 and 18 add `AlarmIncident::codeLink`, always `UNRESOLVED`, and
`valueOneMayRemain` (Q13), and the FEEDBACK and `606C=0` admission with
`CounterBaseline` (Q14). Both have an application caller,
`AxisSession::requestClearAlarm` and `requestCounterZero` (backlog S12). The
counter zero ran on node 2 (trial 323) and node 1 ([9 December 067](reports/P5.md)). On 2026-11-13 `AlarmClearMethod` added the
controlword reset (`6040` `0x0080`, then `0x0000`) beside `2301`. The
[later campaign that day](reports/2026-11-13_velocity_limits_and_fault_recovery.md)
records 11 controlword attempts on both specimens reporting alarm-clear, with
released reports in separate later acquisitions. Nine later explicit `2301`
attempts followed uncertain trial 5323: eight later acquisitions reported
alarm-clear without release, while one alarm recurred. The
[raw review](reports/prompt_50_fault_evidence.json) preserves that failed trial
and observation ordering. These mode-3/FF05 observations do not identify every
fault or qualify other modes, firmware, internal rearm or physical behavior.

[Prompt 31](reports/prompt_31.md) adds conditional native halt/quick-stop coverage
to R06/R12/R13/R20: exact single writes, fresh typed not-running observations and
real-owner urgent/interruption tests. It does not qualify other predecessor
states, velocity/homing stopping, target disposal, braking, torque or reference
effects. [Stop scope and gates](stop_actions.md) remain separate from host tests.
Packets 7 and 16 add the DEC-8 predecessors, session history and the best-effort
`000B`, which never succeeds. One HALT from `001F` ran on node 1 during a 2 rpm move: the drive
reported a stop and `6064` stayed 316 for 26 s (trial 113; the attendant was not sure about the shaft,
[attended report](reports/2026-11-03_attended_bench.md)). The bench
`stop` route then sent a stationary `000B` on each node, unattended: from `000F` and from that halted
`010F`, each drive reported low bits `000` and released (`2100` bit 4). A `QUICK_STOP` now
completes on that report and keeps the release, host-tested by `quickStopReleaseIsTheMeasuredTerminal`
([unattended report](reports/2026-11-03_unattended_bench.md)), retested on hardware on 2026-11-04 (trial 208).
That day also ran a stationary `010F` (reported enabled and unchanged, 207), `000B` with no known predecessor on a released and on a
never-enabled drive, and `000B` during a move, which completes on standstill after the
`standstillObserving` fix (trial 413; [bench report](reports/2026-11-04_bench.md)). On 2026-11-05 a HALT at
300 rpm (709) and a quick stop at about 100 rpm while accelerating (713) completed `OBSERVED`
([report](reports/2026-11-05_motion_and_stress.md)). All of these are drive reports on one firmware.

[Prompt 30](reports/prompt_30.md) adds checked documentary state interpretation
to R08/R10/R20: explicit layouts, raw values and acquisition provenance, unknown
bits and disagreement. It does not close action coverage R06/R13 or firmware
qualification. `prepareEnable` implements the documented position-enable sequence behind a closed
gate. It succeeded on both specimens in the attended session, after the bit 10 fix (`e17271a`);
that is one firmware, not a qualification, and its initial/no-pending-motion provenance is a
caller's statement, not a measured rule. Prompt 57 supersedes the rest of this paragraph: see its section below.

The [connected-board intake](reports/2026-11-02_s2_bench_intake.md) adds actual
USB/design facts to R19 and S2/P4 isolated core compile/link evidence to R04/R20.
That original intake did not establish target communication; the S2 checkpoint
above now does. P4 firmware support and wider physical qualification remain
pending; [platform coverage](firmware_examples.md) keeps these
separate.

[Prompt 29](reports/prompt_29.md) delivers its offline evidence-readiness scope:
one typed application/owner path, retained finite acquisitions, loss/failure
tests and native/firmware builds. The later S2 checkpoint supplies raw acquisition,
while qualification remains pending; the [conflict table](device_conflicts.md)
keeps Q01-Q21 open with exact
measurements and conditional experiment prerequisites. No firmware capability
or canonical read-effect policy changed.

The [independent 27/28 audit](reports/prompt_28.md#follow-up-review) strengthens R12/R17/R20/R28:
captured ingress cannot overtake SDK handoff, invalid GPIOs fail before SDK calls,
SDK command validation is shared, and failed IDF builds retain diagnostic
evidence. These are host/compile corrections, with no new drive permission or
physical qualification.

The [25/26 audit](reports/prompt_26.md#follow-up-review) strengthens passive health
history coverage: qualified expired PDO deliveries retain processing time while
remaining insufficient for READY. Native application, retention and isolated
consumer checks were repeated; no hardware or new profile support is claimed.

The [requirements matrix](requirements_matrix.md) owns the full acceptance criteria.
This ledger tracks the actual milestone evidence and retains every requirement ID
and its current prompt owners. The [source map](source_map.md) and
[prompt 1 report](reports/prompt_1.md) and [prompt 2 report](reports/prompt_2.md)
substantiate the audit and intake entries. [Prompt 3](reports/prompt_3.md) and
the [reviewed dictionary guide](reference/lichuan_review.md) substantiate the
completed documentary policy and remaining feature-specific gates. The
[prompt 4 contrast ledger](reference/drive_contrasts.md) records test-only
N5, EPOS4 and proprietary-frame cases; it adds no installed support.

[Prompt 5](reports/prompt_5.md) adds an actual native CANopenNode fit experiment
and [one selected service boundary](decisions/canopen_stack.md). It establishes
host proof evidence only. [Prompt 6](reports/prompt_6.md) adds concrete contracts,
an actual owner/read/write proof and core-only drive contrasts. Production
controller and vendor drive support remain pending. [Prompt 7](reports/prompt_7.md)
adds the [minimal package](getting_started.md), version freshness and source/install/export
tests. Status, endpoint identity, Classical frame validation and prompt 9's
[exact units/quantization](units_status.md) and prompt 10's [pure axis/reference API](axis_contract.md) and prompt 11's [pure SDO checks](canopen_services.md) are installed. Later, prompt 33 installed the Lichuan profile's gated, unqualified position moves.
[Prompt 8](reports/prompt_8.md) adds real quick/full verification, strict public
documentation and passing Windows quick and Linux GCC/Clang sanitizer CI.

The [prompt-14 audit](reports/prompt_14.md#follow-up-review) strengthens R12/R20
with segmented-upload cancellation boundaries and a toggle-wrap counterexample.
It also supplies current independent review evidence for R32. No runtime or
hardware-support claim changed.

The [review of prompts 15–17](reports/prompt_17.md#follow-up-review) adds regressions
for initial service-proof age/origin, independent matching-response history and
unknown-capture forwarding. R05/R11/R20/R32 retain host-only scope.

[Prompt 18](reports/prompt_18.md) is **Partial**: the fixed TPDO1 sequence,
exact readback and every-step failure handling are implemented and host-tested;
node1 supplied the narrow live result. Broader remapping/timing, persistence
and sample-provenance qualification retain their separate Q17 scope.
The [fresh Prompt 18 audit](reports/prompt_18.md#fresh-independent-audit)
corrects the standard-versus-device evidence distinction and narrows Q17's
dependencies; it grants no new runtime capability or hardware qualification.

## Requirement evidence

The numbers in the owner column trace the original work. Current assignments
and outstanding measurements are in [driver progress](prompts/driver/PROGRESS.md).
The installed Lichuan C profile includes typed raw reads and conditional motion
operations. Host tests and specimen observations leave physical qualification open.

| Requirement | Prompt owners | Evidence now / remaining scope |
| --- | --- | --- |
| R01 | 1-2; recurring all | Prompt 14 refresh records current RS ownership, cancellation and retained-outcome implementations/tests; source map links current proof declarations. Recurring audits remain. |
| R02 | All | Prompt 14 refresh inspects ADS1115/INA228 cancellation/effect/result seams and actual callers/tests; differences from CAN result/release retained. Recurring audits remain. |
| R03 | 5-10, 40-42, 49-50 | Prompt 6 implements prepare/next/advance, typed getIdentity and concrete contexts plus admit/admitUrgent/service/result/release/cancel in the prototype; pure units/axis APIs are now installed under 9-10; 19 adds installed typed raw read contexts/getters; typed identity is host-tested: it works under the explicit `MEASURED_U8` option and fails by default (`DECLARED_U16`) on the measured specimens at `1009`, where raw acquisition succeeds; conditional position/angle, finite velocity and homing operations are host-tested; Conditional shared CLI routes are implemented under40-42. |
| R04 | 5-12, 15, 17, 26-28, 45-46, 49-50 | The C++11 core and `proof_contract` compile without stack or SDK dependencies; optional owner uses the selected C99 client. Prompt 7 source/install/export consumers pass; the core excludes the optional owner/stack. |
| R05 | 5-6, 13-18, 23-25, 45-46 | [Owner contract](can_owner.md) fixes one table, lifetimes and per-call RX/TX/event budgets including zero-budget behavior. Native tests cover copied payload, single RX, reservations, immutable operation deadlines and retained terminals; urgent capacity now has real application-owner tests in 24. Prompt 13 promotes the selected-stack SDO lifecycle with persistent channel quarantine; 15 adds passive node facts and synchronous invalidation to that table; 23 adds the real ordinary application scheduler, two-channel fairness, copied admission/retention, passive dispatch and actual typed read/loop-setting paths; 24 adds reserved urgent/results, cancellation, local controller epochs and finite retained recovery without remote requalification. |
| R06 | 2-4, 19-22, 29-36, 47-50 | Conditional halt/quick-stop in 31, fault-clear/zero-only reference actions in 32, and the gated absolute and relative moves in 33 have real-owner tests. The moves refuse by default: absolute without caller-supplied acceptance and completion evidence, relative without an evidenced wire base. The [full November ladder](reports/P7_effects.md#p5--faults-and-coordinate-changes) has 21 controlword and 11 vendor reset ACK pairs. Two further requests stopped before writing. The [series 54–122 inventory](reports/prompt_50_fault_evidence.json) covers a subset, including uncertain 5323. Five separate December controlword trials reported zero final errors. None proves mechanical release. See [counter zero and reset observations](fault_reference_actions.md#physical-cases). Counter trials include node 2 on 4 November and node 1 on 9 December 2026. Finite velocity (35) and homing (36) now have conditional host lifecycles and owner tests; broader transitions and physical qualification remain pending. |
| R07 | 1-4 | Original bytes verified; every EDS entry and all 53 manual functions reviewed with exact sources. Four Lichuan model scopes and N5/EPOS4 documentary contrasts complete. |
| R08 | 2-4, 19-22, 29-36, 47-48 | All 24 conflicting claim sets retain original alternatives and reviewed dispositions; 21 bounded feature gates remain open. Prompt 29 rechecked original pages/EDS and supplies a [measurement table](device_conflicts.md) separating documentary, host and physical evidence. No firmware winner invented. |
| R09 | 9-10, 21-22, 32-36 | Production exact rational parsing/conversion, independent scales, integer rounding and bounded radians/binary32 quantization are host tested. Pure axis/reference mutation, exact endpoints, freshness/epoch checks and offline preview are host tested under 10; native scaling and drive actions retain later owners. |
| R10 | 9-10, 13-25, 30-32 | Production Status preserves selected call-result semantics/static labels. Production SDO checks and the proof preserve raw U32 aborts separately; acknowledged write retains completion NOT_OBSERVED. Prompt 25 implements passive application communication health and exact counters; real drive/machine-state interpretation remains separate. |
| R11 | 11-18, 23-25 | Real expedited/two-segment SDO proof plus prompt-6 continuous raw event dispatch and boot-up invalidation even when the observation ring is full. Prompt 11 adds installed checked initiation envelopes, legal segmented/abort evidence and real selected-engine vectors. Prompt 13 implements the optional bounded SDO lifecycle and checked 1-32-byte forms; 15 adds pure network codecs, shared node facts and reset/cache invalidation; 16 adds explicit NMT and service eligibility; 17 adds checked actual maps, qualified raw PDO observations and per-route invalidation; 19 adds checked raw SDO/PDO projection with per-field age/skew; 18 now adds the fixed TPDO1 sequence and exact readback, and bench continuation packet 7 the `EVENT_TIMER` `1800:05` raw 0/100 transition with exact readback (host-tested; replayed once on node 2 in both directions, 2026-11-06); broader Q17 scope remains. |
| R12 | 13-14, 21-25, 30-39, 45-46 | Production SDO tests cover copied intent/results, bounded queue/response/overall deadlines, per-route quarantine, abort cleanup and no replay. The [independent prompt-13 audit](reports/prompt_13.md#follow-up-review) adds abort-during-staging and reply-before-controller-confirmation regressions. Prompt 14 adds separate capture/processing observations, adversarial correlation, copied-TX eligibility, binding invalidation and permanent quarantine where reopening evidence is missing. Prompt 27 implements the pinned S3 controller retirement boundary with fake and SDK compile checks; physical retirement remains unqualified; [source/evidence gates](reports/prompt_14_sources.md) stay explicit. Prompt 55 (2026-11-18) adds the timeout abort and a named reuse policy whose default reopens a timed-out route after the owner's own marker, on accepted premises; `NONE` keeps the permanent quarantine. See the [bench trials](reports/prompt_55.md#bench). Q18 remains unqualified. |
| R13 | 2-4, 19-22, 30-39, 49-50 | [P7](reports/P7.md#inventory-and-ownership) counted 194 compact descriptors, four withheld declarations and four reserved exclusions on 20 December 2026. The 196 typed reads include `2300`, signed `607A` and signed `605D`. [I04](backlog.md) also covers the standalone one-use reads of `2301` and `2302`. The 15 conditional settings cover three motion parameters, subdivision, the soft-limit selector, eight DI fields, the loop selector and one heartbeat transition. Output and filter settings and the remaining 32 tuning fields retain their ledger gates. Q20 read effects stay unestablished. The owner-accepted DEC-1 list is risk acceptance, not evidence: it admits ordinary typed reads of all 16 listed rows and `prepareProbe` on `1000:00`, and every row outside it stays gated. Packet 11 read all 16 live on two specimens, which records success, not read effects. Descriptors do not complete setters or actions. |
| R14 | 21-25, 29-36, 47-48 | Prompt 21 decodes documentary DI function/polarity separately from raw output registers and logical monitor levels. Wiring/electrical knowledge and method prerequisites remain independent; explicit DI reassignment is implemented with partial-effect/readback/invalidation tests; no output action is implemented. |
| R15 | 21-22, 29, 32-36, 47-48 | Conditional finite position/angle, velocity and homing APIs have bounded owner tests and retained trigger/completion/stop evidence. Physical scope and firmware gates remain separate; homing requires actual method-specific inputs, direction and reference qualification. |
| R16 | 37-39 | 37 implements static profile/capability queries, checked probe, finite explicit configured-target scans, passive network-only observations and zero-I/O host selection. Timeout/result release cannot recycle quarantined channels. 38 adds 89 reviewed-acquisition reads and the conditional `1017` raw 0 to 1000 workflow. [39](reports/prompt_39.md) adds explicit save and factory restore with separate current and post-cycle verification. Q01/Q18/Q20 and physical qualification remain separate. |
| R17 | 26-28, 40-42, 49-50 | Prompt 26 implements framework-free offline units and fake native read examples plus bounded shared ProbeApp/ProbePlatform. Prompt 27 adds the controller adapter; 28 builds shared Arduino/IDF firmware and an isolated core component. Prompts40-42 implement the shared conditional console; fake/compile results are not physical qualification. |
| R18 | 40-44 | Shared CLI and Python client/campaign family are implemented and host-tested. [Runner contract](runners.md) and [scenarios](bench_scenarios.md): exact values, admission/terminal identity, finite deadlines/counts, independent cleanup, deterministic exclusive evidence, no replay and unknown firmware epoch. No physical campaign qualification. |
| R19 | 29, 43-44, 47-48 | Prompt29 delivers bounded acquisition through the ordinary application; [host checks and limits](reports/prompt_29.md). Prompt44 adds finite host-tested campaign/session orchestration and retained failure packages. Existing S2 raw reads, `1017`, NMT and TPDO1 observations remain scoped to named specimens; see [47](reports/prompt_47.md) and [48](reports/prompt_48.md) for the actual campaigns and their limits. |
| R20 | 7-46, 49-50 | The explicitly registered CTests cover core/units/axis, Classical frames, SDO checks/selected-engine vectors, preview/native consumer/proofs, version/checker/verification/doc failures and planning evidence. Quick runs registered non-full tests; full adds documentation and a separately retained package contract. Prompt 28 adds firmware/platform and build-checker regressions; prompt 29 adds exact-byte acquisition and firmware evidence tests, a fake-only example and an isolated harness consumer; the [stage report](reports/prompt_29.md) preserves the counts for that revision. Generator/object/header and lifecycle tests use the existing registration; typed read tests and preview extend the same registration; current owner integration is in [prompt 23](reports/prompt_23.md), tuning/control is in [prompt 22](reports/prompt_22.md), and preceding settings evidence in the [settings audit](reports/prompt_21.md#follow-up-review). |
| R21 | 1-2, 5-6, 23-25, 45-46 | Common identity/configuration generations and exact-intent fixtures; prompt46 delivers an independent installed module consumer. Real FieldCore CAN integration remains prospective; no framework types imported. |
| R22 | All | Execution branch/base recorded; this prompt uses checked commit/sync delivery; recurring duty. |
| R23 | All; final 49-50 | Current user/package audit, roadmap, backlog, bench and candidate limits documented; the [software candidate review](reports/prompt_50.md) covered the prompt 50 baseline. |
| R24 | All; architecture 5-6 | One selected stack and one documented fixed ownership table, no runtime selection or universal operation engine. Adapter channel/PDO/discovery storage follows the [application capacity set](can_owner.md#capacity-set), with defaults of two channels and eight PDO routes; the installed core has no channel-count limit. The earlier 10528-byte Windows x86-64 observation describes its recorded default layout, not every capacity set. Target sizing, timing and controller qualification remain separate. |
| R25 | 7-8, 49-50 | Prompt 7 delivers C++11 core, installed/exported consumers, independent headers, C++17/no-RTTI checks, exact distribution lists and MIT attribution. Prompt 8 adds verifier/CI/strict docs; prompt49 adds actual exported README compilation and archive links, retaining final candidate evidence in its report. |
| R26 | 1-10, 45-46, 49-50 | Core-only N5 stepper/BLDC and EPOS4 fixtures pass with optional full-step geometry, independent scales and C11 capability/calibration gates. No additional installed driver or vendor sequence. |
| R27 | 5-6, 9-18, 23-25, 45-46 | Generic proprietary address 500/subaxis 2 and servo-without-CANopen-state review attempts pass. Synthetic CANopen profile/owner reject unsupported protocol before admission. Separate real protocol implementation pending. |
| R28 | 5-6, 11-12, 15, 17, 23-28, 45-46 | Classical eight-byte values preserve extended/RTR shape; FD and Classical BRS/ESI combinations explicitly fail. Installed SDO checks narrow service frames while common source-backed VESC/ODrive shapes remain valid. Prompt 27 adds a pinned Classical S3 adapter, host callback/retirement tests and SDK compilation; FD and physical qualification remain pending. |
| R29 | 2-4, 9-10, 21-22, 30-36, 45-46 | Production tests exercise independent command/feedback/load/linear scales and exact time dimensions without full-step geometry. C10 keeps Lichuan ms distinct from acceleration. Pure axis/reference policy is implemented; native/physical scaling qualification remains pending. |
| R30 | 5-6, 29, 45-50 | Explicit test-only N5/EPOS4/proprietary fixtures and synthetic profile do not install or advertise another driver. Actual additional profile/qualification milestones remain pending. |
| R31 | All; 1-2, 9-10, 23-25, 40-42 | Literal conventions mapped to actual prototype functions, contexts and owner methods, with current RS/I2C source evidence. Prompt 25 implements application health/statistics/diagnostic copies; conditional position/angle, finite velocity and homing operations are host-tested; conditional shared CLI routes are implemented under40-42; pure units and axis targets are installed. |
| R32 | All | Prompt 6 separated header ownership, source/fixture work and stronger independent boundary review; corrections verified against actual code and independent native probes. The [prompts 10-11 audit](reports/prompt_11.md#follow-up-review) repeats arithmetic, protocol and package review against current source; no production defect found. Lead owns integration and Git. |
| R33 | All; tooling 7-8, final 49-50 | Five distinct contracts, proof README, source comments and status docs accompany prompt 6. Focused Doxygen on all public proof headers passes without warnings; prompt 8 now enforces strict installed API docs and extraction with real failure fixtures. |
| R34 | All | The selected upstream engine serves integrated production operations through one bounded owner, reviewed in45–46; no second engine or runtime selector. Remaining feature and physical gates stay explicit. |
| R35 | 1-50 | Current owners and delivered subsets are tracked in [driver progress](prompts/driver/PROGRESS.md). Prompts47-48 retain Partial physical qualification; their finite evidence does not close missing observations or related-model fixtures. Prompt 34 closes angle software integration, retaining inherited physical/firmware gates. Prompt 35 supplies conditional finite velocity software while its own device-evidence gates remain open. The [29/30 audit](reports/prompt_30.md#follow-up-review) preserves readiness/decoder versus dependent firmware actions. |

The [backlog](backlog.md) and [device conflicts](device_conflicts.md) track
missing evidence. A descriptor or raw accessor alone cannot establish feature
support.

[Prompt 20](reports/prompt_20.md) adds typed native group reads through the same
engine. R09/R13/R20 retain separate write/scale prerequisites and host-only
qualification. The fresh 20/21 audit implements documented native parameter
ranges (including zero) with concrete pre-trigger evidence, write/readback and
partial-effect tests. Packet 12 adds a typed `2202` selector, register-level only, and
real-owner integration; `2200`, `2201`, `607D` and `6060` keep exact gates in the
[driver guide](driver_settings.md). Packet 13 proves the DI group through the real owner and
keeps per-field DO, filter and `60FE` write gates in the [I/O guide](io_settings.md); the `60FE` read needs Q20 review, and it completed on both specimens under the measured count width (trials 608, 609). [16 December runs 840 and 941](reports/P7_io.md#reads-and-exclusions) confirm that the two-byte zero count did not prevent four-byte reads of both children. No output effect follows.

[Prompt 28](reports/prompt_28.md) adds firmware-built evidence to R04/R17/R20/R25:
Arduino and native-IDF ELF/BIN builds consume the same application/owner sources;
a separate isolated IDF consumer uses only staged portable core files. Host fakes
cover clock failure, pressure, routing and recovery. Installed headers acquire no
SDK dependency. Compile fixtures disable CAN. On configured boards the opt-in
[checked startup](firmware_examples.md#checked-startup-application-settings-and-reset-history)
can open CAN and read drives at boot. Firmware builds leave hardware qualification open.

The [common axis interface](profile_contract.md#common-axis-operations) covers typed motion and observations over the Lichuan owner session. Host fixtures exercise a second dispatch table and N5/EPOS4 scale contrasts. Production and hardware coverage remain limited to the previously recorded scopes.

## Prompt42 native/API/console integration

| Feature | Implementation and host checks | Device evidence |
| --- | --- | --- |
| Explicit simple intent and RPM dimension | `MotionIntent.*`; `motion_intent_test`, `motion_console_test` | Caller scales/prerequisites remain explicit; no boot defaults |
| Absolute/relative/wrapped moves | `ProbeMotion` -> existing `AxisSession`; `motion_console_test`, existing move suites | Native firmware/scale/reference gates retained |
| Finite signed velocity and home | Existing typed operations through `ProbeMotion`; `probe_motion_actions_test` | Reverse, stop, method/input/reference qualifications remain native gates |
| Enable, alarm clear, zero-only device clear | Existing action preparations via `ProbeMotion`; `motion_console_test` | Per-action evidence retained; no hidden enable/save. Prompt 57: `enable AXIS_ID` |
| Normal/fast stop, held recovery and uncertain motion retention | Separate correlations/component records; `motion_console_test`, `axis_session_test` | Best-effort replies never qualify execution; physical stopping not established |
| Shared inventory and exact JSONL | `ProbeConsole.*`, `console_protocol_test.py`; native and pinned firmware builds | Compile/fake parity only |
| Stored-only setup | Explicit caps-only gate with its reason in `consoleCommands` | No native stored-only policy. Motor release became a regular command in prompt 57 |

## Prompt 57 regular drive operations

Implemented and host-tested means the library operation, its console command and its bench route exist and
pass their native tests against fakes; device evidence is what the retained bench records measured on two
CL86-C specimens of one firmware. [P1](prompts/driver/20_enable_stop.md) tracks the remaining
release cases. [P3](prompts/driver/22_configuration.md) tracks field retention and route changes.

| Feature | Implementation and host checks | Device evidence |
| --- | --- | --- |
| Typed mode select (`ActionKind::SELECT_MODE`, `prepareModeSelect`) | `AxisSession::requestModeSelect`, console `mode AXIS_ID 1\|3\|6`, bench `mode1`/`mode3`; `mode_select_test`, `axis_session_test`, `motion_console_test`, `bench_route_test` | The retained mode writes (23 from the power-up report in mode 0, the released starts); other codes stay with prompt 52's probe (D17) |
| Regular enable (`EnableGate::MEASURED`) | `prepareEnable` from the fresh power-up or released report, with the identity input; console `enable AXIS_ID`, bench `enable` start 2; `enable_action_test`, `motion_console_test`, `bench_route_test` | The reviewed record of 177 enables on both specimens, one firmware (111 until prompt 58's recount, [note](records/lichuan_c_enable_mode1.md)); the attended gate stays for unmeasured states |
| Release (`ActionKind::RELEASE`, `prepareRelease`, `classifyRelease`) | The measured release table, the explicit experiment option; console `motor-release AXIS_ID`, bench `release` (`Tr`); `release_action_test`, `axis_session_test`, `motion_console_test`, `bench_route_test` | Rows 1 to 3 measured (21 power-up enables, trial 5991, trial 5405 and 8 of 8); never a standstill claim. After a mode 3 halt, [9 December run 088](bench/20261209-attended/README.md) with `0006` ended uncertain at `C031/0015`. On node 2, [10 December runs 041–042](bench/20261210-attended/README.md) with `0000` returned `8050/0011`. Both remain experiments. |
| Identity policy (`checkIdentity`, `IdentityCheck`) | Product fields refuse, firmware fields flag, in moves, velocity, homing, enable, mode select and release (fix round c); a documented-only match is `UNCONFIRMED`; the application's MEASURED reference (`ActionOptions::identityReference`) also confirms; a move replacement keeps the original's firmware flag; `firmware_unqualified` on every console motion terminal; `reads_test`, `mode_select_test`, `release_action_test`, `move_replacement_test`, the motion suites | Both specimens' identity (`measuredIdentity()`); no other firmware measured |
| Regular commands on their own reads (fix round c) | `ProbeMotion::startAction` (identity, CONTROL for a release, full state, then the request); the shipped consoles attach their axis (`SelectedAxis` in `native_probe` and the probe firmware, the S2 bench console's commissioning helper on its first armed node); `motion_console_test`, `bench_console_native_test`, `bench_console_test` | [S2 measurements](../examples/s2_bench/README.md#heap-plan) show that the second console arming can fail for lack of heap. The commissioning helper shares the record arena. See S65 in the [backlog](backlog.md). |
| Save parameters with optional guards | `prepareSave`, `validatePersistenceReview`, console `persistence save parameters` (self-prepared, counted per node with `setPersistenceCap`), bench `save` (`Ts`: 2300 read before and after, `RouteCaps::persistencePerNode`); `persistence_test`, `probe_commissioning_app_test`, `bench_route_test`, `s2_bench_test` | Node 1 save and cold readback observed in [runs 115, 214 to 229, 234, 246 and 294 to 307](bench/20261210-attended/README.md). Node 2 [retained 1017 at 1000 ms](bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector) after one save. Check each field independently. |
| Factory restore with the backup guard | `prepareFactoryRestore`, console `persistence restore factory settings [without-backup]` (refused unless 2100 reports released), bench `restore` (`Tf`: backup record, refused unless released, backup values printed before the download, guard set, 2300 read before and after, no replacement of a possibly restored backup without `--replace-backup`); `probe_commissioning_app_test`, `bench_route_test`, `s2_bench_test`. Host tests reject a truncated header or final field without changing the buffer. A missing print times out with `backup-print` and no download. | Observed on node 1, 2026-12-11 (B14, [campaign record](bench/20261210-attended/README.md) runs 481 to 532): backup printed, `2300`=1 acknowledged, heartbeat stopped at once, four objects differed after the power cycle; one specimen and firmware |
| Backup record, comparison and typed re-apply candidates (prompt 61) | `recordBackupGroup`, `compareBackup` (same axis and route required), `prepareBackupReapply` (`ConfigurationRestore.h`); bench `backup-compare` (`Tc`, read-only, prints the comparison and the plan; re-apply stays explicit typed writes); `configuration_restore_test`, `bench_route_test`, `s2_bench_test` | Node 1 [runs 489 and 510](bench/20261210-attended/README.md) printed 20 fields and found all 20 unchanged after restore and a power cycle. `1017`, `2100`, `6041` and `6061` changed outside that set. The record is partial and these runs did not test re-apply. |
| Node setting (prompt 61) | `prepareNodeSetting` (2203 baseline read first; explicit restore of a recorded baseline), `nextNodeSetting`, `noteNodeSettingTransmission`, `advanceNodeSetting`, `prepareNodeSettingConfirmation`, `getNodeSetting`; console `node-setting set`, `node-setting restore`, `node-setting confirm before` and `confirm requested` after explicit same-axis rebind and product check, two independent deadlines total; `node_setting_test`, `probe_commissioning_app_test` | [December trials](bench/20261210-attended/runs.zip) 356 and 478 showed stored 5 with replies at 1 under DIP 1. Run 479 restored 0. With SW1–5 OFF, 373 timed out uncertain, 381 and 383 saw `705 7F`, and 382 refused `useaddr 5` locally. Run 393 read 0 at 1 after power cycling. No save or identified SDO response at 5. [P3](reports/P3.md) keeps the unconfirmed-write quarantine and leaves activation and persistence open. |
| Host bitrate reopen (prompt 61) | `TwaiAdapter::selectRecoveryBitrate`, `TwaiAdapter::startedEpoch`, `FirmwareProbe::selectBitrate` (the bitrate fact changes only after the restart), console `bitrate reopen`; `twai_adapter_test`, `firmware_probe_test`, `probe_console_test` | Observed 2026-12-11 (B13, [campaign record](bench/20261210-attended/README.md) runs 443 to 459): 1 Mbit/s to 500 kbit/s after SW6 and a power cycle, and back; both CL86-C specimens |
| RPDO configuration and one host RPDO frame (prompt 61) | `prepareRpdoConfiguration`, RPDO overloads, `getRpdoConfiguration`, `prepareRpdoControlword`, `CanBusOwner::admitRpdo`; console `rpdo configure`, `rpdo send`; the collision check's application-owned `KeptPdoIdentifiers` and live `RPDO_COB_ID`/`TPDO_COB_ID` reads (S25); `pdo_configuration_test`, `twai_adapter_test`, `probe_commissioning_app_test`, `bench_console_test`, `communication_test` | [RPDO4 configuration and asynchronous 000B](bench/20261210-attended/README.md) observed on node 1. Timer reaction remains open. |

## Prompt 58 measured records

Host-tested means the native tests named here pass against fakes; device evidence is what the retained raw
captures show, reviewed record by record in [docs/records](records/). No record is a hardware qualification,
and no bench step of this prompt ran: none was needed, the records come from earlier runs.

| Feature | Implementation and host checks | Device evidence |
| --- | --- | --- |
| Record codec (`Records.h`) | `encodeRecord`, `decodeRecord`, `validateRecord`, `crc32Ieee`, `recordId`; `records_test` | None needed: text and validation only |
| Record checks and evidence builders | `checkRecordMove`, `checkRecordVelocity`, `checkRecordEnable` (stage (c): the identity against the record's, product fields refuse, the firmware flag against the record through `EnableEvidence::recordIdentity`), `makeMoveEvidence`, `makeVelocityEvidence`, `makeEnableEvidence`; the v1 window bound and [checkForwardVelocityTrial](velocity.md#forward-trial-admission) for exact duration, cadence, current loop and scale; `record_checks_test`, `velocity_test` | None needed: pure narrowing before the library's own preparation |
| Load, use, show, drop through the session | `ProbeMotion::loadRecord`, `useRecord`, `showRecord`, `dropRecord`, attended precedence, invalidation on rebinding, configuration, node boot-up and controller recovery; a record-bound run refuses `requestMoveReplacement` and `requestVelocityChange` before any TX; `probe_records_test` | None: host only |
| Console `record` routes and storage hooks | `record load\|show\|use\|drop\|save\|restore`, `RecordStore`, `FileRecordStore`, `EspRecordStore` (restore read-only, `TOO_LARGE` in both builds); the S2 bench console's `BenchAxis` record slots (1408 bytes per node) and NVS store, where a bound position record narrows the armed moves; on the probe consoles only the enable record reaches a route; `record_console_test`, `bench_console_test`, the firmware builds | None: NVS and Preferences storage unmeasured on a board |
| Reviewed enable record | [`lichuan_c_enable_mode1.record`](records/lichuan_c_enable_mode1.record); `reviewed_records_test` decodes it and checks every value | 177 enables, both specimens, five start pairs |
| Reviewed relative position record | [`lichuan_c_position_relative.record`](records/lichuan_c_position_relative.record); `reviewed_records_test` | 217 completed library moves, 6..300 rpm, ramps 100..1000 ms, up to 38200 counts (narrowed from decision 4) |
| Reviewed forward velocity record | [`lichuan_c_velocity_forward.record`](records/lichuan_c_velocity_forward.record); `reviewed_records_test` checks it decodes and that it opens nothing | 102 attended runs; `2201=1000` INFERRED, so the record is refused (`BASIS`) and [the later reads](reports/P2.md) lack loop and shaft evidence; quick stop narrowed to 6..40 rpm, HALT to 6..30 rpm, start to `C050/0015` (S20 and S21) |
| Absolute position and homing records | None | Three absolute library moves; homing: 11 admission records, all refused before any write. No record |

## Prompt 60 user units

Host-tested means the native tests named here pass against fakes. The ramp law the Lichuan
gate uses is MEASURED from retained drive reports
([ramp analysis](bench/20261127-p60-ramp-analysis/README.md)); no new bench step ran, and the
prompt's bench exit step is decided in stage (d).

| Feature | Implementation and host checks | Device evidence |
| --- | --- | --- |
| Acceleration request and ramp time | `AccelerationRequest`, `PreparedRampTime`, `prepareRampTime` (`Axis.h`); `ramp_time_test`: hand-computed tables for mm/s^2, rpm/s, turns/s^2, deg/s^2, gears, polarity, every rounding, ties to even, the allowance, inclusive range edges, storage edges and every refusal | None needed: pure arithmetic |
| Lichuan start-from-rest ramp | `prepareAccelerationRamp`, `PreparedAccelerationRamp`, `RampError`, the boxes (`Position.h`); `RampUse`, `RampSource` (`Settings.h`), `MoveProfile::rampSource`, `VelocityProfile::rampSource`; `MoveError`/`VelocityError` `RAMP_SOURCE` and `RAMP_CHANGE`; `acceleration_ramp_test`: both modes, every refused use, the boxes' edges and ties, the same SDO traffic as native milliseconds on the move and velocity rigs, the checked placement (use, binding, speed, time) before any frame, records and the evidence's range never widened; `velocity_change_test` and `move_replacement_test`: an acceleration-form run admits no change or replacement | MEASURED: 348 position starts (both directions) and 314 velocity starts from rest, both specimens, one firmware; the boxes (moves 2..300 rpm, 100..1000 ms; velocity 6..3000 rpm, 200..2000 ms) lie inside the bounding box of the measured points, with unmeasured corners; deceleration (three HALT runs), changes (seven runs) and homing (none) stay native |
| Console unit forms | `speed VALUE RATE FRAME`, `accel VALUE ACCEL FRAME`, `move ... speed ... accel ... configured`, `velocity ... accel ... configured`, home speeds; `decel`, homing and retarget ramps in acceleration form refused unconditionally; changes of an acceleration-form operation refused (`move_change_console_test`, `motion_change_console_test`); the `ramp_value` record in JSON and text; `ProbeMotion::requestVelocity` with a profile, `setSimpleAcceleration`; `motion_console_test`, `motion_change_console_test`, `console_protocol_test`, `s2_console_test`, and `repository_test`'s rule that the console calls no conversion of its own; the firmware builds | Host only; the bench routes stay native |

## Prompt 51 host SYNC scope

[P4](reports/P4.md) accounts for all 89 communication and mapping keys.
The host tests cover old-ID invalidation, deferred submission, peer collisions,
loss of one member's confirmation and retained per-axis stop results. The
[offline consumer](../examples/device_evidence/README.md) qualifies reordered
feedback only after a synthetic retirement boundary. No qualification count changes.

The finite portable codec/scheduler, independent owner admission/retirement,
TWAI integration and shared finite console are software scope. Conditional
TPDO1 type1/255 uses the existing typed configuration path. The existing
Communication groups already cover all nine requested read rows.
[The prompt51 report](reports/prompt_51.md) records actual checks and trials.
[Two-axis 10 ms feedback](reports/prompt_56.md#sync-10-ms-30-minutes) passed
for 30 minutes. [Clocked Shutdown](bench/20261217-clocked/README.md) changed
state on node 1 without a following SYNC on both images. In the
[same-pass dispatch retest](bench/20261217-clocked/README.md#timing-in-run-1101)
the S2 processed the TX report before the next nominal instant and the
changed TPDO after it. The native firmware test covers expiry. Q27 same-cycle
sampling and Q28 within-cycle timing, start latching and withdrawal remain open.

## Prompt 52 changes during motion

Velocity changes, speed/ramp changes and absolute target replacement have typed
APIs, owner integration, shared console routes and direct/adversarial tests.
The [initial measurements](reports/prompt_52_measurements.md) distinguish
observed effects, ignored active-curve writes and remaining uncertainty. Gates
are per field and specimen; no new family-wide or physical qualification is
claimed. The [P2 report](reports/P2.md) describes the remaining motion checks.

## Prompt53 application concurrency

Per-axis console attachments, retained changes and independent stops, reserved
group results and configurable owner capacity compose existing public operations.
Native tests exercise concurrent motion and refusal/fault/loss under pressure;
they do not qualify a physical group stop. [The multi-axis guide](multi_axis.md)
keeps M16 shared-stop and Q28 synchronous-start gates visible. No installed
profile or common motion API is added merely to represent a group.

## Prompt 62 wired stop line

Prompt 77 reuses the typed DI and `2101` facts for finite starts, homing checks
and terminal observations. Snapshot/edit/restore uses the existing `2400`
typed setting. No new vendor meaning, generic raw-write route or hardware
qualification is assigned to these rows. The [prompt 77 report](reports/prompt_77.md)
records software checks and specimen blockers.

For prompt 77 the retained B1–B3 records cover readback, reversible DI edits
and no-motion admission checks on both specimens. Host regressions also cover
conflicting home assignments, an input becoming active during velocity setup,
and aged evidence before a move download. Protocol 19 exercises the B4 host
window through the existing move and velocity routes in a native fixture.
Physical B4 still needs a qualified relation between command and reported
position. Connected-switch reactions and homing remain owner trials.

| Feature | Implementation and host checks | Device evidence |
| --- | --- | --- |
| One DI stop input (function 5 or 6, polarity bit) | `prepareStopInput`, `getStopInputs`, `getStopInputLevels` (`StopInput.h`), through the ordinary `prepareIoSettings`; console `io stop-input`; `stop_input_test`, `settings_write_test`, `probe_settings_app_test` | None: writes of codes 4 to 6 wait for the owner (COMMON); the polarity rule rests on one DI3 reading |
| Stop input capability fact | `Capabilities::stopInput`, `Capability::STOP_INPUT`; `stop_input_test` | Not a device fact: the application sets it from a readback |
| Example `StopLine` and its ESP GPIO hooks | `StopLine`, `EspStopLine`, board macros and Kconfig, shared firmware startup and service; console `stopline`; `stop_line_test`, `multi_axis_console_test`, firmware builds | [Wired tests](reports/prompt_62.md#remaining) still need the optocoupler and watchdog fixture. Responses to line loss, timeout and return for functions 5 and 6 remain unmeasured. |
| Line first in a group stop, line-trip group | `GroupStop::attachLine/dropLine`, `GroupStopCause`, console trip service; `group_stop_test`, `multi_axis_console_test` | None |

Every row is host-tested only; the reaction to function 5 or 6 stays backlog M15.

## Prompt 55 communication self-repair primitives

| Feature | Implementation and host checks | Device evidence |
| --- | --- | --- |
| Timeout abort `0x05040000` after possible TX | `SdoClient::expire`; `sdo_transfer`, `sdo_reconciliation`, `nmt_services`, and abort frames counted in the owner, action, move and bench suites | Node 1 saw 2,067 short response timeouts and 2,067 reopenings. Replies arrived in the same owner turn. Abort count was zero. |
| Named reuse policy, owner marker, no-marker reopening, accepted-correlation mark, reuse refusal and re-acceptance | `CanBusOwner::setSdoReuse/sdoReuse/reacceptReuse`, `SdoClient::settleWithoutMarker/reopenAfterDrain`; `sdo_reconciliation`, `can_bus_recovery`, `owner_self_repair` | All 2,067 markers reopened the route under the accepted policy. Q18 remote retirement remains unqualified. |
| Stops before repair, explicit marker after a stop | Owner stop placement and `admitDrainMarker` policy form; `owner_self_repair`, `can_bus_recovery`, `link_watch` | One best-effort `000B` ended unconfirmed. A marker reopened the route. A later stop observed release without sending. |
| TX lifetime, NO_LISTENER, one restart entry point and its causes | `setTxLifetime`, `noListener`, `recover`, `RecoveryCompletion::causes`; `owner_self_repair`, `twai_adapter`, `link_watch` | The unplug trial saw one restart. A later expired marker left the controller when the cable returned. |
| Presence observations | `Health` presence fields; `owner_self_repair`, `probe_console` | With node 3 absent, peers 1 and 2 continued to answer. In the repeated trial the absent route showed three unanswered requests. |
| Retry classes | `RetryClass` on every prepared context, `classifyRead`, `NmtTransfer::retryClass`; `retry_class`, `owner_self_repair` (NMT is M), `bench_route` (one trigger after a forced timeout, a quick-stop reissue of `000B` only) | The timed-out trigger was sent once. A subsequent stop had a separate outcome. |
| Console and bench routes | `ProbeConsole` `reuse`, `txlifetime`, `health link` and new terminal fields; S2 `L`, `U`, `y`, `z`, soak tail; `probe_console`, `soak`, `link_watch`, `bench_route`, `s2_soak_test.py`, `s2_bench_test.py`, `s2_pdo_test.py` | The S2 ran the bench routes. The shared-console `drv bus` read was omitted. |

The [18–19 November evidence](reports/prompt_55.md#bench) covers short
runs on two CL86-C drives. [Later repeats](reports/prompt_55.md#findings-and-next-work)
also recorded local timeouts. Neither set establishes a general recovery bound.

The [optional bus package](../packaging/bus/README.md) exposes the CANopen services, owner, Lichuan axis binding and TWAI outside the examples. Its package tests cover installation and linking. Drive and firmware qualification use the existing operation evidence.

The common feedback tests cover independent position and rate calibration, stale or mismatched evidence and preservation of the original measurements. Contrast fixtures exercise absolute, relative, wrapped and finite-velocity requests with independent position and speed scales.

## Prompt 70 application startup and persistence

| Feature | Software path | Device evidence |
| --- | --- | --- |
| Versioned CRC A/B axis table | `AxisSettingsStore`, `prompt70_settings_test` | [5 December run 144](reports/prompt_70.md) retained both axes across an MCU reset. [Runs 675–681](bench/20261210-attended/README.md) loaded schema 2 generation 2 and saved and reloaded generation 3. |
| Checked read-only startup and reboot acknowledgment | `StartupChecks`, `startup_checks_test` | [Runs 401–414 and 734](bench/20261210-attended/README.md) recorded a reply without a heartbeat, mismatches and manual acknowledgement. All 165 repetitions in 734 reached `ack_required` on both lanes. See S31 and S73–75 for recovery limits. |
| MCU reset history and guarded snapshot | `ApplicationEventLog`, `EspApplicationStore`, `application_event_log_test` | [Runs 144–148](reports/prompt_70.md) recorded a fresh RAM log after reset and software reset reason 3. The task-watchdog test was unavailable on that image (S32). The NVS export has no reader (S30). |
| Console application settings and reports | `ProbeConsoleStartup`, shared runtime and board hooks | [Runs 1001–1004](bench/20261216-sync/README.md#startup-regression) passed the startup checks after both communication inventories. The S2 console selected one axis at a time (S65). |

## Prompt 69 application I/O

The shared Arduino/ESP-IDF worker supports an SP706-gated stop line, a debounced stop
button and mapped axis switches, enable permit, supply relay, per-axis brake and
four status LEDs. Fake GPIO and native CAN tests exercise health loss, resumed WDI,
delayed or failed stop delivery, permit loss and brake sequencing. Drive-side
assignment uses volatile register readback. DO and 60FE writes retain their
per-field gates. Electrical behavior, switch latency under load, brake timing and
drive response to loss of CAN remain unqualified. [Stage report](reports/prompt_69.md)

Prompt 75 adds application-owned runtime declarations, passive per-node observation and protected monitor-only routes. The S2 protocol addresses retained records by node and trial. Fixture qualification, tested capacities and UART rate results are recorded separately in [report 75](reports/prompt_75.md).

[Prompt 74](reports/prompt_74.md) adds per-node application presence, managed transfer evidence, checked reconciliation and a bounded controller restart policy. The report distinguishes native tests, S2 measurements and outstanding physical qualification.
