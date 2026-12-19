# Prompt 23 — ordinary CAN owner dispatch and retained results

Date: 2026-10-30. Promptset v2 continues on `promptset/motorcontrol-can`, upstream
`origin/promptset/motorcontrol-can`, original base `7878f7c`. Entry commit
`084c2708f221fc828f7225bfbdc8360449dfb3a3` had a clean worktree/index; fresh
fetch showed 0 ahead/0 behind. No new branch, remote or sibling mutation.

## Status and owned scope

*Packet 1 re-evaluated this stage as Complete with inherited gates, under the usable-prerequisite rule. See [PROGRESS](../prompts/PROGRESS.md).*

**Owned software delivered; stage Partial solely on inherited 19/Q20.**
The existing raw read lifecycle is implemented and usable on an explicitly
established channel. Prompt 19's non-consuming bootstrap probe remains blocked
by missing read-effect evidence. COMMON does not permit marking that prerequisite
complete, so 23 retains Partial without deferring any of its ordinary-owner
deliverables. Remapping/settings gates in 18/20–22 are not owner prerequisites.

Implemented `examples/common/CanBusOwner.h/.cpp`, a narrow borrowed controller
interface, real typed read/confirmed-setting integration and the offline native
consumer. The installed core remains unchanged C++11 without I/O, clocks, heap
or scheduling. Urgent capacity, full cancellation, controller retirement/recovery
and real motion remain with their named later prompts; no success stubs exist.

## Source refresh and actual evidence

Every inspected checkout is clean and unchanged from 22. The audit delta is
owner scheduling, copied admission, retention and integration rather than
another tuning review. No unchanged sibling suite was rerun.

| Checkout | HEAD | Implementations, callers and focused tests inspected |
| --- | --- | --- |
| MotorControl-RS | f812d7c1d364a03be86f02ae8f648dc8fca23d42 | RtuBusOwner.h:11–25/47–87/90–184: copied expectations, local IDs, non-consuming result/release; cpp:75–146 reserves/copies before publication, :367–406 cyclic producer heads and fixed deadlines. ProbeApp.cpp:620–635/1911–1936/1973–1982/2282–2287 yields/advances typed work outside owner. bus_owner_test.cpp:148–193/253–311 and bus_scheduling_test.cpp:453–485/551–575 cover retention, mutation, IDs and fairness. |
| ADS1115 | 235af3e8c722661a89a44766a4ccd903a654f6fe | 02_owner_safe_poll/main.cpp:79–100/246–279/300–331 keeps locking/controller calls in application and checks terminal kind/sample validity. Sensor retry/recovery is not imported. |
| INA228 | b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b | INA228.h:239–271 separates identity, generation and payload validity; cpp:940–965 revokes trust while preserving diagnostics; test_basic.cpp:3200–3220 rejects unrelated adoption of active work; bringup and IDF callers use matching pollJob/takeJobResult. |
| MB85RC | 1bf7c293549b1038b2d8f3b7a8d655fa74201e6e | Header:165–177/853–890 and cpp:1272–1278/1554–1559 retain then consume terminal results and borrow transfer buffers. test_basic.cpp:5483–5497 preserves failed prefix/blocks new admission; DiagnosticCore.h:143–170 is an actual caller. CAN deliberately copies input and keeps RS-style non-consuming result/release. |
| FieldCore-node | 5ad9292dc8481cf08be9a61f662495a6474d1da0 | Rs485Task.cpp:1241–1296 schedules yielded module work and lets WAIT release bus; Rs485MotorModule.cpp:340–392/640–679 retains correlation/results across invalidation. test_rs485_task_fake.cpp:3581–3622 allows another sensor during motor reservation. Motor integration remains dormant in build_graph.md:161; no CAN integration claimed. |

RS roles `admit/service/result/release`, `RequestId/SequenceId/BusAdmission/Completion`
are preserved. RS producer sequences do not themselves reserve axes; CAN adds
explicit logical-axis/physical-peer exclusion. No UART/CRC/timing, sensor replay,
consuming getters or borrowed transfer-buffer policy is imported.

The selected adapter/stack and prompt-6 storage proof were reopened. The new
owner uses the actual `SdoClient` directly; it does not wrap the old synthetic
bridge. The pinned CANopenNode source remains `9b8beed8367241e96ac03f916cd5a500bcb2cf23`.
Source-confirmed: protocol replies have no host transaction IDs; nextTx marks
possible TX, controller confirmation is separate, and existing receive dispatch
handles PDO/network before SDO. Unknown: real peer/session retirement and Q20
read effects. No contradictory manufacturer claim was resolved or physically
measured. Native example routes/words are explicit fake fixtures, checked against
the existing EDS 1200/1014/2500/2501 shapes, never installed drive configuration.

## Implementation and review decisions

- One borrowed adapter retains the authoritative channel/node/event/PDO table.
  Six copied request/result slots, two reservations and two active associations
  add scheduling. There is no second receiver or current node registry.
- Admission reserves terminal storage and copies every service byte/expectation.
  Results stay immutable until explicit release. Foreign/stale handles and
  nonwrapping serial exhaustion reject without changing output or queued work.
- Cyclic eligible-producer selection skips busy channels; sequence FIFO and
  physical-peer exclusion preserve settings ownership without blocking other
  nodes or passive events. Each service call has explicit bounded RX/TX/report/
  start budgets, including all-zero expiry without I/O callbacks.
- `beginOperation` permits several prerequisite operations under continuous
  exclusion, with a fresh strictly increasing operation ID and immutable deadline.
  Operation stepping and all interpreted results remain outside the scheduler.
- A small adapter seam exposes authoritative route/policy inspection and accepts
  an optional initial queue cutoff. This preserves owner waiting age without
  rewriting transferred budgets or native admission timestamps. Native defaults
  remain unchanged and direct cutoff/invalid-ID tests were added.
- Controller enqueue, exact-token actual TX reports, protocol confirmation and
  effect uncertainty remain independent. The first download guard notifies the
  actual settings context before possible handoff; it is not called for cleanup.
  Typed loop write/ACK/configuration sync/readback retains its original token.
- Strong independent review found inconsistent same-peer quarantine handling:
  beginSequence could publish an immediately unusable reservation, and active
  work could survive its revocation. Both are corrected. Independent alternate-
  channel regressions prevent later ACK/segmented success or staged segment TX.
- Final review preserves raw observer diagnostics for rejected FD/future frames
  without qualifying them; valid extended/RTR format copies remain available.
  A Release compiler warning exposed an unbounded test response helper; explicit
  supported widths/capacity now guard it. Checks were not weakened.

Maintainability: one concrete application class and fixed value/callback types
express current work. Existing SDO/native codecs, passive invalidation, typed
contexts and configuration epoch checks are reused. No runtime settings engine,
motion dependency or speculative profile was introduced. The current
[owner contract](../can_owner.md) replaces obsolete proof-only guidance while
the original proof/reports remain retained evidence. README, CHANGELOG, maps,
coverage, progress, backlog, roadmap and verification inventory track this stage.

Delegation: `p23_sources` (`gpt-6.1-sol`, high) performed the read-only recurring
audit and owned the disjoint independent native suite. `p23_review`
(`gpt-6-astra`, high) reviewed ownership/correlation against actual code.
`p23_example` (`gpt-6.1-sol`, medium) owned the three native consumer files.
Lead owned shared contracts, routing mutations, adapter seams, integration,
documentation, formatting and Git. Workers made no Git/sibling/hardware changes.

## Verification and delivery

Local tools: Python 3.12.10, CMake/CTest 4.0.1, Ninja 1.12.1, GCC 15.1.0,
Doxygen 1.13.2 and clang-format 14.0.0. Clang/Linux sanitizers are unavailable
locally; the existing Linux GCC/Clang sanitizer jobs run on the final commit.

Focused Release strict C++11 owner and native example builds pass; 10/10 focused
owner/service/read/settings/passive suites pass. The owner suite passes 1,152
checks. Host measurements: owner 2,888 bytes plus the existing separately owned
adapter; Completion 272 bytes (Windows x64 GCC). These are not an embedded ABI,
stack/PSRAM budget or measured hardware service-gap guarantee.

| Check | Result |
| --- | --- |
| `python scripts/verify.py --mode quick --build-dir .build/p23-quick` | Pass, 40/40 registered contracts; repository, version and object freshness checks included. |
| `python scripts/verify.py --mode full --build-dir .build/p23-full` | Pass, 41/41 contracts plus independent package checks and strict Doxygen 1.13.2. |
| Isolated source/export/install consumers | Pass, C++11/C++17 and no-RTTI; exact 22 installed headers, no application owner, reference, Python, SDK or stack requirement in the core package. |
| Strict documentation | Pass, 22 installed public headers and the application owner interface; 1,333 members and 61 free functions extracted. |
| `python scripts/check_promptset.py` | Pass, 137 protected artifacts, 99 EDS indexes/202 typed entries, 53 manual-only items and 24 conflicts retained. |
| `git diff --check` | Pass. |

These local runs tested the integrated task-owned working changes over entry
commit `084c270`, rather than claiming that entry commit already contains the new
owner. Command, tool/version, status and artifact records are retained under
`.build/p23-quick/20261030T140533096588Z-79980-rv660mve` and
`.build/p23-full/20261030T140546953475Z-23912-52tgna1n`, with summaries in their
parent directories. No disposable cleanup removes prior evidence.

Staged integrity, committed integrity, push, fresh ahead/behind and exact
final-commit CI status are checked for the delivery handoff; its CI receipt is
retained as `.build/p23-final-ci.json`. No hardware traffic, firmware build or
physical qualification is claimed.

## Follow-up review

Prompts 22–23 · 30 October 2026 · Reviewed revision `8926356f381f302467d0f54a15e551cc1830c72f`

Reviewed commits `084c270` and `8926356`.

### Findings and corrections

1. **Real-owner tuning failure coverage was incomplete.** The existing tuning
   suite tests each read row and settings failure directly against `SdoClient`.
   The new application-owner suite exercised the actual loop setting only on
   success. Prompt 22's resumed integration requires retained partial effects
   through that owner. Added actual `prepareControlSettings` scenarios using
   copied admission, scheduling, pre-TX notification and retained completion:
   guard rejection before possible TX, unconfirmed download with late ACK, and
   acknowledged download followed by
   either control readback field failing by abort, timeout or value mismatch.
   Assertions preserve the acknowledged prefix/timestamp, partial readback,
   uncertainty, immutable owner results, getter sentinels, one configuration
   withdrawal and exactly one download. Another node progresses while the result
   remains unread; an unread ACK prevents configuration synchronization.
2. **Unused request storage duplicated the node generation.** Removed the private
   `Slot::nodeGeneration` field and its assignment. The reservation still owns its
   lifecycle dependency, and the copied completion retains the original native
   generation. No validity check or evidence was removed. No new abstraction,
   service engine, receiver, node table or installed dependency was introduced.
3. **The tuning guide called its direct service fixture an application owner.**
   Corrected that distinction and linked the real owner failure-path tests.
   Updated the current owner guide, CHANGELOG and progress without promoting
   blocked prerequisites or physical qualification.

No additional functional defect was established in the owner, finite raw tuning
reads, complete-candidate validation, atomic getters or generated access policy.
The existing fairness, capacities, copied data, nonwrapping IDs, exact TX reports,
deadline/quarantine and passive event tests remain active. No urgent/cancel/
recovery API or motion implementation was added.

### Source review and disputed scope

Reopened original [EDS](../reference/vendor/LC_StepDriverCAN_V1.1.eds) `[2500]`
lines 1559–1566 and [EN86](../reference/vendor/86C_CANopen_user_manual_en.pdf)/
[ZH86](../reference/vendor/86C_CANopen_user_manual_zh.pdf) PDF p19 (printed 17),
including rendered tables. They establish U16/RW and selector values 0/1/2.
The 2500 row documents no drive-state precondition, activation interval or reset
sequence. EN86 p19 also confirms mA/percent/ms for 2502–2507 while 250C has no
time unit; the opaque 251A–2520 tail still has no reviewed manual semantics.

One reviewer proposed blocking every changed 2500 candidate because Q09 remains
open. A second independent review and the lead's original-page inspection found
no contradiction in the existing narrow native register transaction: explicit
applicable model, documented selector domain, continuous exclusion, conservative
configuration withdrawal, matching ACK and exact new-epoch readback. It claims
neither qualified physical loop activation nor a measured firmware contract.
No guessed disabled-state, encoder scale, delay or firmware predicate was added.
The guide now states that boundary explicitly. Q09 remains open for the other
unestablished tuning domains/effects and physical model/firmware qualification;
the 32 withheld mutations remain withheld. No ledger permission or source claim
was expanded, and no hardware measurement was made.

Error-history/communication ownership was rechecked independently against the
canonical ledger and its regression: 1003 reads remain 19; configuration reads
1005/1014/1017/1200 remain 19; PDO-record reads and communication
writes retain their named 38 assignment. This audit adds no catch-all group.

### Recurring sibling refresh

All current sibling worktrees are clean and revisions are unchanged from 22/23.
Actual implementations plus a caller or focused test were read; unchanged
sibling suites were not rerun.

| Checkout | HEAD | Actual inspected seam |
| --- | --- | --- |
| MotorControl-RS | `f812d7c1d364a03be86f02ae8f648dc8fca23d42` | Tuning.cpp:55–95, ControlSettings.cpp:4–33 and their validation tests; RtuBusOwner.cpp:75–146/367–406 copies/reserves before publication and cycles producer heads; ProbeApp.cpp:1611–1625/1911–1936 advances typed work outside owner. |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe` | ADS1115.cpp:273–328 whole-candidate validation; owner-safe-poll main.cpp:246–279 checks retained terminal kind/sample before publication. |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | INA228.cpp:466–545/940–965 separates candidate validity and evidence withdrawal; test_basic.cpp:2523–2554 rejects invalid candidates without I/O; bringup CLI main.cpp:336–374 is the actual owner caller. |
| MB85RC | `1bf7c293549b1038b2d8f3b7a8d655fa74201e6e` | MB85RC.cpp:2017–2062/1272–1278 variant policy and retained results; test_basic.cpp:5483–5497 retains prefix/blocks admission; DiagnosticCore.h:143–170 consumes actual results. |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0` | SettingsService.cpp:38–74 publishes whole candidates; Rs485MotorModule.cpp:50–75/340–392/640–679 and Rs485Task.cpp:1241–1296 retain identity/results while releasing bus waits; fake-task test:3581–3622 permits unrelated work. Read only. |

CAN retains RS-style non-consuming result/release, copied admitted data and
external operation stepping. Sensor retry/consuming getters, MB85RC borrowed
buffers, ESS register values and firmware requirements are not imported.
Selected-stack source/pin and existing SDO uncertainty behavior were also
reopened; the audit does not change that boundary.

### Verification

Local tools: Python 3.12.10, GCC 15.1.0, CMake/CTest 4.0.1, Ninja 1.12.1,
Doxygen 1.13.2 and clang-format 14.0.0. Linux sanitizers/Clang remain unavailable
on this Windows host; the existing remote jobs provide those gates.

| Integrated check | Result |
| --- | --- |
| Strict Release C++11 build and focused owner/preview/SDO/reconciliation/network/NMT/PDO/read/settings/tuning suites | PASS, 10/10. Owner suite: 2,252 checks, including eight new actual settings failure scenarios. |
| `python scripts/verify.py --mode quick --build-dir .build/p2223-audit-quick` | PASS, 40/40 contracts; repository/version/object freshness and negative checker tests included. |
| `python scripts/verify.py --mode full --build-dir .build/p2223-audit-full` | PASS, 41/41 contracts plus independent package checks and strict Doxygen. |
| Isolated source/export/install consumers | PASS: C++11/C++17/no-RTTI, exact 22-header inventory; no application owner, Python, SDK, ledger or selected stack requirement in the core package. |
| Strict public documentation | PASS, 22 installed public headers plus the owner interface, 1,332 members and 61 free functions extracted. |
| `python scripts/check_promptset.py --check-git-ref HEAD`, repository and diff checks | PASS; all 137 protected artifacts, 99 indexes/202 typed entries, 53 manual functions and 24 conflicts retained. Staged bytes and committed HEAD are rechecked at delivery. |
| clang-format `--dry-run --Werror` on the changed owner/test files | PASS. |

Host measurement after removing unused storage: owner 2,840 bytes (previously
2,888), Completion unchanged at 272 bytes, Windows x64 GCC. This is not an
embedded memory or service-gap qualification. Existing entry baseline focused
checks also passed 6/6; independent owner/service checks passed 4/4, and final
independent delta review repeated all 2,252 owner assertions successfully.

The integrated local runs cover task-owned changes over entry `8926356` and
record that worktree rather than claiming the entry commit contains the audit.
Retained command/tool/status logs are
`.build/p2223-audit-quick/20261030T142740042717Z-59132-_bdl5gtf` and
`.build/p2223-audit-full/20261030T142740117495Z-62340-yq739qw2`; each parent has
`summary.json`. The final-commit CI receipt is retained separately in
`.build/p2223-audit-ci.json` after remote inspection. No test was disabled or
weakened and no prior evidence was deleted.

The review left the prompt 22 mutation questions and the inherited Q20 read-effect gate open. No firmware or hardware test ran.
