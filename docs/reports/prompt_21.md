# Prompt 21: digital I/O

**Resumed by packet 13, 2026-11-03.** [Packet 13](handoff_19_33/packet_13.md) verified DI writes through the real owner and repaired two gaps: readback now compares the `2400:00` count, and an active context refuses a hand-edited code. DO polarity and functions, DO codes 2 and 3, `60FE` and the `2401..2407` filters keep per-field gates with no typed write. No specimen has accepted a DI write, and physical trials P1 to P4 have not run. Prompt 21 stays Partial. Gates: local full verifier; CI passed at `99ff2b0`.

**Current correction:** the [20/21 audit](prompt_21.md#follow-up-review)
implements the confirmed native setting subsets and corrects this checkpoint's
blanket blocker rationale. The original read-only checkpoint and its checks
below remain historical evidence; current status is still Partial for the
specific unresolved groups, not for the now-implemented settings.


## Scope and status

**Partial.** All 23 assigned readable rows are implemented as four typed native
groups, including documentary DI codes/polarity and checked `getIo`. Four
reserved entries remain excluded. Reassignment, filters and explicit output
actions retain the precise evidence gates below; their validation, partial
effects, readback and invalidation tests remain owed to 21. No unsupported
setter/action stub or raw integer-write substitute closes those obligations.

Entry commit `6eb900b09fb8f6d8d63729e4525576eec6d32310`, clean index/tree and
fresh fetch ahead/behind 0/0. Execution identity version 2, original base
`7878f7c`, same branch `promptset/motorcontrol-can`, upstream
`origin/promptset/motorcontrol-can`. Prerequisites 19/20 remain Partial; this
independent chunk consumes their verified ordinary raw-read/service machinery,
not their missing probe/write contracts. No later prompt is executed.

## Frozen scope and implementation

| Group | Exact readable rows | Native interpretation |
| --- | --- | --- |
| `IO_INPUT_CONFIGURATION` | `2400:00..08` | Nine U16 values: count, complete polarity word, DI0..6 raw codes and documentary labels. |
| `IO_OUTPUT_CONFIGURATION` | `2400:0C..0F` | Four U16 exact-address raw words; conflicting DO semantics remain unresolved. |
| `IO_INPUT_FILTERS` | `2401..2407:00` | Seven U16 coefficients; no assumed time units/ranges/defaults. |
| `IO_OUTPUT_COMMAND` | `60FE:00..02` | U8 count, U32 value and mask readback; no electrical or terminal-map claim. |
| Reserved exclusions | `2400:09/:0A/:0B/:10` | Never uploaded or written, including contradictory manual aliases. |

`IoSettings.h` extends the existing `DriverGroup`/`DriverContext` pattern.
`prepareDriverRead`, `nextDriver`, `advanceDriver` and `getIo` reuse the same
read implementation, matching, immutable deadlines, retained raw abort/effects,
generation checks and conservative age/skew. The four fixed plans use 9/4/7/3
of the existing 15 fields; `IoObservation` owns at most nine provenance entries.
No second context engine, node table, receiver or larger owner capacity appears.
The core remains C++11, framework/allocation/I/O/clock free.

Unknown codes, high polarity bits, arbitrary count values and numeric extremes
are preserved. Count values do not drive enumeration. `getDriver` explicitly
rejects I/O kinds before its four-entry provenance copy; `getIo` rejects old
driver/other kinds and incomplete/stale/invalidated sources. Candidate publication
is atomic. Configuration, function, value/mask, logical monitor level and wiring
remain independent. Physical knowledge flags stay false. Reads do not modify
configuration/reference generations or claim an atomic device snapshot.

The canonical ledger adds separate read coverage for these 23 rows. Generation
now publishes 62 read descriptors in total without widening write/access/effect
policy. Validator tests restrict read owner 21 to the exact non-reserved rows.
Original metadata, conflicts, source IDs/hashes and whole-object/write coverage
remain unchanged. All upload effects remain unqualified.

## Source review and remaining mutation gates

Original EDS lines 1343-1558 and 2035-2059 were reopened. Rendered EN86 p18,
ZH86 p19, OP86 p7 and ZH57 p8/p17, plus EN86/ZH86 p8/p17 and OP86 p6,
were compared with the original EDS. All six retained vendor source hashes
match the canonical source records. No original bytes or extracted evidence
were changed. [I/O guidance](../io_settings.md) owns the detailed source table
and mutation prerequisites.

Source-confirmed: exact native widths/access/subindices, DI function codes
0..13 and polarity bits 0..6. Independent review corrected a new comment/example
label from “unused” to the source's **undefined** for code 0. Whether an input
is unused remains an independent application fact.

DI writes are not blocked by the output address conflict: they lack applicable
drive/NMT-state and reassignment/activation behavior, function-combination
constraints and effects on active enable/stop/limit inputs. A checked current
assignment/level prerequisite cannot be replaced by a permission Boolean.

DO address/function conflicts remain Q06: EDS/ZH86 p19 use polarity `:0C` and
functions `:0D/:0E/:0F`; EN86 p8/p18, ZH86 p8 and OP86 p6 use
`:0B/:0C/:0D/:0E`. Codes 2/3 exchange running/drive-state and homing meanings;
only two polarity bits are described. Filter ranges/equation/units remain Q08,
with EDS defaults `50,40,100,4000,10,2,16` versus OP86's 2.

Output actions remain Q07: selected-model terminal mapping and complete
value/mask zero/clear/untouched-bit/sequential-update semantics are missing.
OP86 p7 has a CL57-C/OL57-C header; ZH57 p8 calls bits 16/17/18 DO0/1/2,
while p17 calls them DO1/2/3. Those claims do not establish an 86C mapping,
a fourth output or a writable union. Hardware absence alone is not the blocker;
the specific applicable facts are missing. No confirmed admissible mutation
path is currently established.

21 retains whole-candidate model/state/range/reserved-bit validation before TX,
immutable admitted settings, confirmed partial writes, uncertain effects,
readback/mismatch behavior, configuration/prerequisite invalidation and later
real owner integration. No reset/save/fault clear/enable/protective reassignment
is generated by any implemented path. The source review, raw reads and fake
prerequisite fixture do not close those mutation or hardware criteria.

## Live sibling audit and deliberate differences

All six checkouts below were clean and unchanged at their named revisions.
Implementations, callers/tests and relevant verifier/workflow registration were
reopened; unchanged sibling suites were not rerun. FieldCore remained read-only.

| Source / HEAD | Actual seam and caller/test |
| --- | --- |
| RS `f812d7c1d364a03be86f02ae8f648dc8fca23d42` | `profiles/ess_rs/DriverSettings.h:18/275`, implementation `:435/759/776`; `test/io_test.cpp:112-162/169-210/252-278` and installed consumer `:239-244` exercise `getIo`, unused/method-dependent inputs, whole-candidate and partial/uncertain effects. ProbeApp uses `getDriver`, not `getIo`. Names/context reuse matches RS; native codes/units/permission do not transfer. |
| ADS1115 `235af3e8c722661a89a44766a4ccd903a654f6fe` | Owner-safe-poll example `:246-278` matches terminal kind/configuration generation. Sensor auto-recovery is not motor policy. |
| INA228 `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | Public header `:168-270`, implementation `:870/1320-1330`: state, outcome and sample validity remain independent. No new generic health state is copied. |
| PCA9555 `498178e4d9e4acb6fab7d8b816ad5021efe8806a` | Public header `:73-94/333`, implementation `:294-316/1018/1046/1077`, test `:1382`: intent/readback/uncertain masks and fenced RMW. Output latch readback is not measured pin voltage. |
| MCP45HVX1 `c6c7feefd79b9fc16ddc7b7786ad187e5185fde6` | Implementation `:510/552/591/611`, public header `:498`, test `:1080-1128` and firmware callers: explicit terminal/shutdown controls, register acknowledgement separate from external electrical effect. |
| FieldCore `5ad9292dc8481cf08be9a61f662495a6474d1da0` | `include/TunnelMonitor/contracts/AuxInputs.h:12-29`, `src/input/AuxInputs.cpp:74-96/110`, native AuxInputs tests `:43/89/118/147`: enabled/known/active, cached/fresh and channel validity independent. No FieldCore type is imported. |

Independent source and final boundary review used `gpt-6-astra` high. Disjoint
sibling/test/example work used `gpt-6.1-sol` high. Workers did not mutate Git or
shared types/ledger/registration. The lead owned contracts, read implementation,
ledger/generation, CMake/package/consumer integration, docs and final checks.
Independent review found no runtime defect and the code-0 wording correction
was applied. New code follows the repository formatter without broad cleanup.

## Verification and documentation

The focused strict Release GCC 15.1 build and two new CTests passed; the native
suite reports **7,230 checks**. All 23 literal rows pass through the real fake
`SdoClient`; assertions cover every partial read failure position, service
outcome, wrong correlation/width, immutable admission, reserved exclusions,
raw limits/masks/all DI codes, unknowns, wrong-kind/stale getters, sentinel
preservation, zero/extreme time, age/skew and deadline/invalidation. Assignment,
output command and logical observation are tested separately. Test-only method
prerequisites use explicit external known/active premises and unused-input intent,
without claiming a production homing API or physical qualification.

| Integrated command | Actual result and retained evidence |
| --- | --- |
| `python scripts/verify.py --mode quick --build-dir .build/p21-quick` | PASS: 36 registered contracts, repository/registration and real version/object freshness. `20261030T120553454324Z-42024-ec3n8uxh/summary.json`. |
| `python scripts/verify.py --mode full --build-dir .build/p21-full` | PASS: 37 registered contracts, independent package contract, source/relocated install/export consumers, C++11/C++17/no-RTTI and strict Doxygen/API extraction of all 20 public headers. `20261030T120553454324Z-89108-rj3bu5lh/summary.json`. |
| `python scripts/check_lichuan_ledger_test.py` / `python scripts/generate_lichuan_objects_test.py` | PASS: 68 / 38 cases. After adding the precise pending mutation prerequisites to canonical rows and regenerating documentation, both suites and exact generated freshness passed again. |
| `python scripts/check_promptset.py --check-git-ref HEAD` | PASS: 99 indexes, 202 entries, 53 manual items, 137 original/committed artifact hashes. INDEX and post-commit HEAD checks accompany delivery. |
| `git diff --check`; changed handwritten C++ formatter check | PASS; generated files were regenerated rather than manually formatted. |

Local tools: Python 3.12.10, CMake/CTest 4.0.1, Ninja 1.12.1, GCC 15.1.0,
Doxygen 1.13.2. Lead formatter 14.0.0; the worker used 23.1.3 on its owned
test/example and the lead checks final formatting. Required unavailable local
Linux sanitizer toolchains remain distinct from final-commit remote CI. There
is no physical test or settings-write qualification in this stage.

Public Doxygen, [I/O guide](../io_settings.md), compiled offline example,
isolated consumer, README/CHANGELOG, generated accounting, API/source maps,
PROGRESS, roadmap/backlog and requirement coverage describe actual support and
pending obligations. CLI routes remain assigned to 40-42. Commit/sync and
required exact-commit CI accompany final handoff on the recorded branch.

## Follow-up review

Prompts 20–21 · 30 October 2026 · Reviewed revision `afc51c057c788568c2e2d6a5dd49691873ac05e7`

Reviewed commits `6eb900b` and `afc51c0`.

The existing 32 raw read rows and getters had no reproduced runtime defect.
**Two substantive scope gaps were confirmed and fixed:** missing settings
software was being treated as a blanket manufacturer-evidence blocker. The
confirmed parameter and DI setting groups are now implemented, rather than
closed by raw reads or unsupported setters. Both prompts remain **Partial** for
their genuinely unresolved groups below, with physical qualification separate.

### Primary evidence and corrections

| Earlier claim | Rechecked original evidence / applicability | Corrected scope |
| --- | --- | --- |
| No admissible position-parameter write can be implemented without a future control-history API. | EN86/ZH86 PDF p11: 6081 U32 0..3000 rpm, 6083/6084 U32 0..2000 ms. P12 places writes after position mode/6040=15 and before a separate bit-4 trigger. EDS 6040 is WO. | Implement actual retained control completion, checked state and continuous owner exclusion. Never upload 6040 or emit enable/mode/trigger preambles. |
| Missing DI drive-state/uniqueness/activation rules prohibit explicit reassignment. | EN86 p8/p18 and ZH86 p8/p18-19 consistently permit CANopen DI configuration: 2400:01 bits0..6 and :02..08 codes0..13, RW U16. | Implement whole-candidate explicit DI register settings and exact readback; do not invent state/uniqueness/order rules or claim electrical safety/activation. |
| Unknown zero-speed/ramp physics excludes native zero settings. | Both original mode tables explicitly include zero; the parameter-setting step precedes the motion trigger. | Accept all documented native bounds. Zero speed is not a stop API, and zero ramp establishes no physical acceleration/trajectory guarantee. |

Original EDS/PDF hashes match the canonical source records. Relevant originals
were rendered under `.build/audit20-sources`, `.build/audit21-sources` and
`.build/audit2021-lead`. No immutable bytes/extracts/conflict alternatives were
edited. The canonical ledger records the corrected prerequisites and eleven
conditional setting rows separately from read/whole-object/hardware coverage.
Generic descriptor write policy remains qualification-required; no raw escape
or blanket writable capability was generated.

Source-confirmed facts are the native addresses, widths, access, code/range and
documented sequence distinctions above. Continuous exclusion, inclusive age,
host write order and the conservative monitor admission subset are explicit
application policies. DO/range/frame conflicts remain contradicted or unknown.
No device/physical behavior was measured.

### Implemented contracts

`Settings.h`/`Settings.cpp` introduce one concrete `DriverSettingsContext` for
two finite native groups, reusing existing group readback and SDO work/terminal
types. No second service engine, node table, receiver, scheduler, heap, clock or
future motion context was added. The context is **2432 bytes** on local GCC
Windows x86-64; this is not an embedded stack/resource qualification.

`prepareDriverSettings` accepts explicit CL86-C/OL86-C identity, the actual
successful matching `6040:00=0x000F` download, subsequent checked STATUS/MONITORS
and current native parameter snapshot. Mode1, agreed status low bits7 and monitor
running/alarm/disabled bits clear define the supported pre-trigger subset.
Age starts at the earliest observation/admission bound, including time zero.
The owner-issued reservation precedes all prerequisites and remains live through
readback; every step checks it and the actual current binding. Tokens are local
exclusion, never CANopen wire correlation. Other control/mode/target/RPDO work
must revoke or be excluded by the sole application owner.

`prepareIoSettings` accepts only the documented DI candidate. All seven
functions and polarity bits must be explicitly selected; defaults are invalid
so partial initialization cannot silently replace protective assignments.
Unexplained polarity bits come from fresh matched prior readback. Duplicate
documented codes are legal; no invented firmware constraint is introduced.
Only changed fields are written, in deterministic source order. Changing an
active input assignment/polarity can immediately affect enable/stop/limit
behavior; no electrical/physical safety is implied by a register operation.

Both preparation paths validate complete candidates atomically. Overloaded
`nextDriver/advanceDriver` copy yielded payloads and consume matched retained
terminals. Per-field acknowledgements, requested words, times, raw aborts and
possible/uncertain effects survive later failures. Readback uses the same native
types and exact full candidate; mismatch prevents publication. No-op candidates
succeed from fresh prior evidence with no TX or epoch change. Local cancel is
neither rollback nor motor stop. No automatic retry, save, reset, fault clear,
controlword/mode write or hidden protective reassignment is emitted.

`noteDriverTransmission` advances the actual application/axis configuration
epoch once, before possible controller handoff. Stale prepared targets/read
snapshots then fail normal epoch checks. Only the exact continuously reserved
transaction finishes its frozen old-epoch downloads. After releasing old results,
`SdoClient::advanceConfiguration` updates the same healthy idle route for actual
new-epoch readback. It rejects pending/retained/cleanup/quarantined work, wrong
identities, generation exhaustion and NMT conflicts; it cannot reopen ambiguity
or renew liveness. Cache callbacks/PDO revocation precede binding publication.
Node state, timestamps, histories and original sample tags remain independent.

Independent integration review caught and corrected two defects in the new
implementation before delivery: local withdrawal during unqualified readback
must propagate nested read uncertainty; and old PDO slots need explicit fresh
new-configuration map replacement after withdrawal. New map evidence does not
qualify samples: same-ID delayed bytes still require producer/ingress retirement
or another existing proven boundary. Repeated configuration advances before
map restoration are covered without allowing rebind or quarantine reopening.

### Sibling revisions

All seven sibling worktrees were clean, with no revision delta. Implementations,
actual callers/tests and workflows were reopened; unchanged suites were not run.

| Checkout / current HEAD | Rechecked implementation and caller/test seam |
| --- | --- |
| MotorControl-RS `f812d7c1d364a03be86f02ae8f648dc8fca23d42` | DriverSettings/ControlSettings, getDriver/getIo, whole-candidate and partial-effect tests, installed consumer/ProbeApp and motion-profile snapshots. Names and role meanings reused, not ESS widths/state limits. |
| ADS1115 `235af3e8c722661a89a44766a4ccd903a654f6fe` | Owner-safe-poll terminal/config generation consumption; sensor auto-recovery is not motor policy. |
| INA228 `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | Configuration/calibration validation, read effects, freshness/generation handling and callers/tests; no sensor rollback imported. |
| BME280 `d538f2e203ee26d6ddbc86f86d2b0cf4c73a6e98` | Staged candidate/readback and stale-sample generation regression. |
| PCA9555 `498178e4d9e4acb6fab7d8b816ad5021efe8806a` | Shadow/observation fencing, partial masks and uncertain output tests; latch readback is not measured level. |
| MCP45HVX1 `c6c7feefd79b9fc16ddc7b7786ad187e5185fde6` | Explicit terminal/shutdown controls and firmware/native callers; register acknowledgement versus electrical effect. |
| FieldCore `5ad9292dc8481cf08be9a61f662495a6474d1da0` | Motor configuration/reference invalidation and AuxInputs enabled/known/active projections/tests; read-only consumer reference. |

### Verification and documentation

Fresh baseline GCC15.1 strict Release audit passed 11 focused CTests, including
3,091 read, 2,108 driver-read and 7,230 I/O-read checks. The new independent
settings suite passes **26,992 checks**: real fake-controller prerequisite
acquisition, literal writes, exclusion/revocation, every partial write/readback
failure position, raw aborts, masks/codes/ranges including zero, no-op/sparse
requests, invalid defaults, immutable inputs, matching/new epochs, old target
rejection, mismatches, stale/wrong-kind atomic getters and deadline/cancellation
uncertainty. Existing adapter regressions plus new callback/PDO restoration
vectors pass. The preview and isolated native consumer use actual public APIs.

| Integrated check | Actual result / retained evidence |
| --- | --- |
| `python scripts/verify.py --mode quick --build-dir .build/audit2021-quick` | PASS: 37 registered contracts, repository/registration and real version/object freshness. `20261030T125112005341Z-90456-aygm4r1d/summary.json`. |
| `python scripts/verify.py --mode full --build-dir .build/audit2021-full` | PASS: 38 registered contracts, independent exported/relocated installed consumers, C++11/C++17/no-RTTI and strict Doxygen/API extraction of all 21 public headers. `20261030T125112005341Z-42448-uuqzqboa/summary.json`. |
| Settings and PDO native regression | PASS: 26,992 / 591 checks respectively, including repeated epoch changes before map restoration. Existing read/driver/I/O and service/network/proof suites also pass integrated registration. |
| Ledger / generator Python contracts | PASS: 69 / 38 cases, including wrong setting scope/owner/access, absent implementation versus host-test claims and false hardware qualification. |
| `python scripts/check_promptset.py --check-git-ref HEAD` | PASS: 99 indexes, 202 entries, 53 manual functions, 24 conflicts and all 137 original/committed artifact hashes. INDEX and post-commit HEAD checks accompany delivery. |
| `git diff --check`, new/changed handwritten portable C++ formatter check | PASS; generated files were regenerated, not manually edited. |

Local tools: Python 3.12.10, CMake/CTest 4.0.1, Ninja 1.12.1, GCC 15.1.0,
Doxygen 1.13.2 and formatter 14.0.0. Windows has no supported Linux sanitizer
runtime. Physical qualification remained open.

### Remaining scope

Prompt 20 still owns direction/CAN meaning, subdivision conflicting range/default
and scale activation, soft-limit frame/bounds/enforcement and mode-transition
effects. Current/holding remains solely 22. Prompt 21 still owns disputed DO
address/function/polarity, unbounded filter semantics and physical output actions:
86C sources do not establish terminal bit identity; OP86's 57C header and ZH57's
DO0/1/2 versus DO1/2/3 labels cannot be imported as an 86C writable union.
Those dependent groups retain their own validation/effect/readback obligations;
they are not closed by this audit. Actual settings must be integrated through
the full owner when prompts 23/45 resume. Missing hardware blocks qualification,
not the implemented independently supported software.
