# Prompt 30: drive-state interpretation and enable/release evidence

**Status, 2026-12-08.** Software complete; the prompt is archived. The sections below are dated records. Release
is no longer absent: prompt 57 added `prepareRelease` with its release table, tested in
`test/release_action_test.cpp`. Both specimens ran enables from 2026-11-03 and regular releases in prompt 66's
2026-12-05 soaks. [P1](P1.md) subsequently reviewed seven release experiments.
Mode-specific behavior, independent stop travel and holding torque remain open.

**Reopened by audit W8.** [Packet 10](handoff_19_33/packet_10.md) added `interpretStatusword`, which `getStateInterpretation` now calls, with the reviewed `2100` masks beside it.

**Resumed by packet 15, 2026-11-03.** [Packet 15](handoff_19_33/packet_15.md) added `prepareEnable`, `AxisSession::requestEnable` and `noteActionWithdrawal`. At that point only an attended trial could open the gate. The bench route followed in `01190cf`. [Prompt 57](prompt_57.md) later added the conditional `MEASURED` path.
[Packet 15](handoff_19_33/packet_15.md) records the attended enables and the bit 10 fix. Gates: local full verifier and firmware gates; CI passed at `3b0ce14`. Statements below that the enable lifecycle is pending describe the earlier contract.

The [29/30 audit](prompt_30.md#follow-up-review) rechecks the original
assignment, implementation and source gates, adding direct overlap and real
boot-up publication regressions without changing action support.

## Status and scope

**Partial.** Passive documentary state
interpretation through the existing checked raw-read path is implemented,
integrated, independently reviewed and host tested. Enable/release
operations, their owner lifecycle and action acceptance tests remain pending;
no unsupported placeholder is counted as implementation. Prerequisites 19, 20
and 29 retain their separately recorded unresolved scope.

Execution continues on `promptset/motorcontrol-can`, upstream
`origin/promptset/motorcontrol-can`, entry commit
`faf3662d3571ba3d820a471a1d46c04e2d0d996e`. Entry fetch was 0 ahead / 0 behind,
with an empty index. Promptset version 2
and original base `7878f7c` are unchanged. The lead owns final Git/CI checks and
delivery. Three unrelated untracked `.vscode` files were observed and preserved.

## Source review and decisions

Original EN86 PDF pp11-13, 17-18; ZH86 pp11-13, 17-18; ZH57 pp12-13, 18; OP86
pp9-11 were reopened and relevant tables rendered. EDS sections `[6040]`,
`[6041]`, `[6060]`, `[6061]` and `[2100..2102]` were read directly. The five
original file hashes match the canonical ledger. No original material was
modified. The [durable guide](../drive_actions.md) owns the source/transition
table and the precise boundaries below.

- Confirmed documentary subset: controlword-associated low-three status patterns,
  positive modes 1/3/6 and the monitor bit definitions, including inverted
  enabled/released bit 4. These do not form a complete CiA402 state decoder.
- Contradicted documentary fields: EN86 alarm bit 7, zero-speed bit 10 and
  target-effective bit 12 versus ZH86 alarm bit 3 and running bit 14. ZH57 and
  OP86 describe alarm bit 7 and running bit 14. OP86's internal CL57-C/OL57-C
  header was observed despite its 86C filename/cover. This is retained source
  applicability uncertainty, not a newly selected firmware dialect.
- Position enable 6/7/15 and approximate 10 ms spacing are documented separately
  from the later position trigger. A blanket claim that enable ordering is
  undocumented would be incorrect. The unresolved prerequisite is concrete
  initial-state/no-pending-motion provenance; fresh mode 1/released/nonrunning
  flags and a newly acquired reservation cannot establish it.
- Velocity start order conflicts across sources, and retained-target/mode-change
  effects remain unresolved. A previous interrupted curve resuming on enable
  is a counterexample hypothesis, not measured behavior.
- No reviewed source establishes a motor-release CAN command/effect pairing.
  Status low bits 0 after `6040=0` do not prove release. Torque/brake/reference
  effects cannot be supplied from generic CiA402 or MotorControl-RS behavior.

No device fact was physically measured and no production action gate was closed.
Manufacturer clarification or a separately reviewed finite experiment must
resolve the dependent facts. The [device-evidence procedure](../device_conflicts.md)
owns acquisition prerequisites. No CAN transmission, firmware flash or motor
operation occurred. In the separately authorized bench follow-up, COM15 initially
failed before opening; after the user reconnected ESP-Prog2 and detached the PCB,
the probe-only UART opened and closed with no data written. With the target UART
reconnected, a no-reset ROM attempt failed, then automatic EN/BOOT entry succeeded
and identified ESP32-S2FH4 revision 1.0 / 4 MB flash. Both logs are retained and
the MCU remains in the bootloader. This establishes target UART/automatic entry,
not drive semantics or S2 firmware support; see the current
[bench record](../hardware_bench.md).

## Current sibling audit

All listed worktrees were clean at this review. Sibling suites were not rerun,
and no sibling files were edited.

| Source / revision | Actual seam inspected and intentional difference |
| --- | --- |
| MotorControl-RS `c0f124bdd6bb8c5da8a879e09ebb452752b11ae6` | `ActionOperation.h`, ESS `Actions.cpp`, action tests and `docs/ess_actions.md`: explicit command/effect pairs and separate acknowledgement/observation. ESS release at 0x002D is not a CAN command. New HEAD since prompt 29; current action evidence was reopened. |
| ADS1115 `235af3e8c722661a89a44766a4ccd903a654f6fe` | `examples/02_owner_safe_poll/main.cpp`: one serialized owner and bounded time budgets; sensor retries are not imported. Revision unchanged. |
| INA228 `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | `invalidateHardwareState` and `getDeviceIdentity` in `src/INA228.cpp`: invalidation retains accumulated evidence and revokes verified validity. Revision unchanged. |
| FieldCore-node `5ad9292dc8481cf08be9a61f662495a6474d1da0` | `Rs485MotorModule.cpp` admission/wire/setup/trigger/completion projections and readiness invalidation: observation, execution uncertainty and health stay separate. Read-only; revision unchanged. |

Final refresh found RS at `2642c30bd5f4cb1ee16050665e813101194bb5de`, clean.
The only intervening commit records its portability audit in two documentation
files; inspected action/owner code and tests are unchanged. The other sibling
worktrees remained clean. No uncommitted behavior was attributed to HEAD.

## Implementation and independent review

The integration contract is `State.h`/`State.cpp` with checked
`getStateInterpretation`, using STATUS and MONITORS through `getStateBlock`.
Explicit `StatusLayout` values name documentary alternatives; raw fields,
unknown bits and mismatch survive interpretation. No second read/service
engine, device I/O or implicit action is introduced. The aggregate read window
and five owned provenance entries preserve sequential-sampling skew. The combined
getter requires SDO STATUS/MONITORS blocks: their nine bytes cannot fit one
Classical TPDO. A later independent failed block does not erase completed raw
state evidence; current target/lifecycle/freshness checks still apply.

The native preview, source/installed consumers and isolated IDF component
consumer call the actual getter. Export/header inventories include it, the new
guide is exported and included in Doxygen, and the relocated package test runs
the preview. Tests use the real CanBusOwner and selected SDO service with a small
fixed fake wire; a heartbeat is delivered while an upload is active. They assert
literal uploads, retained results, all status/monitor bits, every low-bit pattern,
mode bytes, source isolation, disagreement, age equality, changed epochs,
incomplete reads, failure-preserved history and output-on-failure atomicity.

An independent source reviewer challenged both a blanket enable blocker and
the apparent `6040=0` release shortcut against original pages. The lead retains
shared API, build and Git ownership. Strong source/code review used `gpt-6-astra`
at high effort; independent ecosystem/integration and adversarial test work used
`gpt-6.1-sol` at high effort on disjoint files. The lead rechecked original table
images, actual code and combined diff. Review found no decoder runtime defect;
it corrected UNSPECIFIED documentation to say all status meanings remain unknown
and removed test comparisons of padding across separate successful publications.
The hardcoded checker fixture was updated for the real added artifacts without
weakening its negative cases. No source fact, ledger policy or generated object
permission changed.

Maintainability: one profile header/source with a direct checked getter reuses
existing acquisition/provenance validation. Its only loops copy two and three
provenance entries; storage is fixed and caller owned. There is no action engine,
profile base, SDK dependency, allocation, hidden time source or fallback state
machine. Common action enums were not installed without a concrete lifecycle.
README, CHANGELOG, guide, preview, source/API maps, coverage, backlog, roadmap and
progress distinguish the implemented decoder from remaining action scope.

The current raw-read lifecycle uses its overall processing-time cutoff;
passive interpretation cannot override it. Future action receive/processing
precedence, exact transitions, uncertainty and owner integration remain owned
by 30. Passive decoder tests cannot be substituted for those action tests.

## Verification and remaining scope

| Check | Actual result |
| --- | --- |
| Original PDF/EDS hash comparison | PASS for EN86, ZH86, ZH57, OP86 and EDS against the canonical ledger |
| Focused decoder | PASS: 6,841 checks through the real fake owner/service; `.build/p30-state-focused/Testing/Temporary/LastTest.log` |
| Integrated native regressions | PASS: `python scripts/verify.py --mode full --compiler gcc --build-dir .build/p30-full`, 53/53 CTests, GCC 15.1 / CMake 4.0.1 / Python 3.12.10 |
| Package consumers | PASS: exported-source and relocated C++11/C++17/no-RTTI, 23 independent installed headers, isolated native applications/preview and IDF CMake boundary |
| Strict Doxygen | PASS: 1.13.2; full verifier and a focused rerun after adding the guide to INPUT |
| Promptset / ledger / generated freshness | PASS: `check_promptset.py` (214 Markdown files, 137 original hashes), `check_lichuan_ledger.py`, `generate_lichuan_objects.py --check` |
| Formatting / diff | PASS: clang-format 14 for new header/source/test; `git diff --check` |
| Exact delivery CI | Windows quick, Linux GCC/Clang sanitizers and Arduino/IDF builds run on the pushed delivery revision; their final status is reported with that commit in the handoff, not inferred from previous CI. |
| Hardware qualification / action tests | NOT RUN; unresolved action semantics and fixture evidence remain separate |

Local combined-tree evidence is retained in `.build/p30-full/summary.json` and
its timestamped run directory. The final commit/sync and exact-commit CI result
are reported in the handoff; no older green run verifies this change.

| Original requirement | Disposition |
| --- | --- |
| 1. State interpretation / transition table | Documentary decoder and source-backed conditional transition table delivered; firmware-qualified action interpretation remains gated |
| 2. Concrete enable/release lifecycle and common action evidence | Pending; no always-unsupported placeholder or fictional release command installed |
| 3. Explicit admissibility / setup / confirmation / consequences | Source table and precise gaps delivered; actual timed lifecycle/torque/reference semantics remain pending |
| 4. No stale-target enable | Missing initial/retained-motion provenance explicitly blocks the action; a new reservation or fresh mode/status alone does not supply it |
| 5-6. Real action work, independent outcomes and precedence | Existing owner/service/read regression evidence retained; new action-specific integration and timing tests remain pending, not claimed by decoder tests |

Stage status remains Partial
until confirmed enable/release semantics, real finite operations and all their
owned acceptance checks are complete. The next evidence work is a concrete
enable admission/retirement boundary and a source-backed release command with
its admissible states and consequences; neither is supplied by this decoder.

## Follow-up review

Prompts 29–30 · 2 November 2026 · Reviewed revision `992b2e22697569ed4096500c474fba44b30c0048`

### Findings and corrections

The lead and three independent reviewers reread both original prompts in full
and inspected commits `accaa3e` and `1d68ccd`, current code, actual callers,
tests, build/export inventories and original device sources. No runtime defect,
incorrect bit transcription or unnecessary alternate engine was confirmed.

Two missing direct regression cases were added to `test/drive_state_test.cpp`:

- Passing the result's live `target` subobject as the getter's current target
  returns `ReadError::OVERLAP` without changing the result or read context. This
  tests a legal alias, without invalid object lifetimes or reinterpret casts.
- A boot-up frame received through the real owner advances the actual node
  epoch. Checked interpretation with that current epoch rejects historical data
  with `ReadError::TARGET`, preserving the raw context and earlier result. No
  additional request is transmitted.

The stale coverage R35 summary omitted delivered work after prompt 21. It now
links current progress: 1-17 Complete, 18 Blocked, 19-30 Partial, 31-50 Pending.
Production code, public contracts, source ledger and generated policy are
unchanged. The small test addition reuses the existing rig and snapshot helper;
no new fixture framework, storage or service implementation was needed.

### Original scope and evidence

| Scope | Audit conclusion |
| --- | --- |
| 29: finite harness and records | DeviceEvidence uses the ordinary ProbeApp and sole owner; construction/inspection is passive. Plans/reviews, exact requests, consumed terminals, failed evidence, traffic, loss counters and timing are retained in fixed storage. |
| 29: adverse outcomes | Exact-byte success, abort, timeout, stale reply, boot-up, interruption, trace loss, cancellation races and no replay are covered. Firmware keeps DEVICE provenance; experiment admission does not change generated read effects. |
| 29: conditional device work | Ordinary non-changing acquisition remains Q20 gated. The implemented experiment route is finite typed unknown-effect reads; state-changing sequences still require an exact independently reviewed fixture/action. UART ROM identification does not qualify CAN semantics. |
| 30: decoder | Original source layouts remain separate. Raw mode/status/monitor fields, unknown bits, disagreement and five acquisition intervals survive. Publication validates current target/epoch/age atomically through existing checked getters. |
| 30: enable | Position 6/7/15 with nominal 10 ms spacing is documented before a separate position trigger. Missing evidence is a producible initial/no-pending-motion boundary, not the sequence itself. Fresh mode/released/nonrunning observations or a new reservation do not prove old trajectory retirement. |
| 30: release | No applicable source specifies the CAN release command and its torque/reference effects. `6040=0` associated with low status bits zero is not that contract. |
| 30: remaining implementation | Concrete enable/release APIs, retained controlword/action evidence, owner lifecycle, stale-target and fault-at-each-step tests, and action deadline/cancel precedence remain pending. Decoder tests cannot discharge those requirements. |

Both stages remain **Partial** with their existing precise gates. No source-backed
production action was found hidden behind an overly broad blocker. Unknown
prerequisites were not replaced with caller permission flags or generic CiA402
semantics. The existing read contract makes consumption at the overall cutoff
settle DEADLINE, even for an earlier service terminal; future action tests must
state their precedence explicitly rather than assuming RS timing behavior.

The original EN86 pp8,11-13,15,17-18; ZH86 pp8,11-13,15,18-19; ZH57 p12;
OP86 pp9-11 and relevant EDS sections were reopened. State/monitor diagrams and
conflicting output tables were visually inspected. All five original hashes
match the canonical ledger. The alarm/motion layouts, monitor release inversion,
positive mode encodings and WO controlword access match the implemented scope.
No device fact was corrected or physically measured during this audit.

### Ecosystem sources

| Checkout / final revision | Actual source seams and delta |
| --- | --- |
| MotorControl-RS `363255a5b4cbf3d539c2756ad48d84a25a5cfb36` | `ActionOperation.h`, ESS `Actions.cpp`, action tests, `_bench_evidence.py`, `bench_session.py` and verifier workflow. Separate acknowledgement/observation and uncertain effects remain relevant; ESS release values do not transfer. Production action/bench sources unchanged since `2642c30`. |
| ADS1115 `235af3e8c722661a89a44766a4ccd903a654f6fe` | Owner example, `takeResult`, atomic sample/token tests, HIL verdicts and CI. Explicit result consumption is retained; sensor retry/recovery is not imported. Unchanged. |
| INA228 `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | Hardware invalidation, checked identity, tracked diagnostic reads, validity/destructive-read tests and CI. Current validity is revoked without erasing history; actual sensor consuming reads do not establish Lichuan read effects. Unchanged. |
| FieldCore-node `5ad9292dc8481cf08be9a61f662495a6474d1da0` | Motor module admission/wire/setup/trigger/completion projections, actual host fixture and verifier. Health and observed completion do not replace execution evidence. Unchanged and read-only. |

Initial RS inspection saw `9849bd9` with concurrent TL57 prompt-document edits;
these were committed by the other session before final inspection. All final
trees were clean. No uncommitted behavior was attributed to HEAD, and no sibling
was changed or tested by this audit.

The handoff recheck found RS at `6145bd8a12eda501cd1b3dcbf561b8ce39373a61`, clean.
Its two additional commits change five prompt/audit documentation files only;
the inspected production and test seams remain unchanged.

### Verification

Independent focused checks pass: DeviceEvidence 1,468, firmware probe 910 and
state interpretation 6,953 assertions. The native evidence example passes.
An independent quick verifier passed 52/52 selected CTests; quick mode explicitly
omits package and Doxygen. Integrated full verification passed:

| Check | Result |
| --- | --- |
| `python scripts/verify.py --mode full --compiler gcc --build-dir .build/audit2930-full` | PASS: 53/53 CTests, package consumers and strict Doxygen 1.13.2 |
| Exported/relocated package | PASS: independent headers, C++11/C++17/no-RTTI, isolated native applications and IDF CMake boundary |
| `python scripts/check_promptset.py` | PASS: local links, prompt inventory and 137 original hashes |
| `python scripts/check_lichuan_ledger.py` / `generate_lichuan_objects.py --check` | PASS: source/scope and generated freshness unchanged |
| clang-format 14 and `git diff --check` | PASS for the added tests and combined changes |

The full run used GCC 15.1, CMake 4.0.1 and Python 3.12.10; exact commands/logs
are in `.build/audit2930-full/summary.json`, run
`20261102T113133172430Z-51456-mxaiuh9g`.
Local independent evidence also lives under `.build/audit2930-harness`,
`.build/audit2930-contracts` and `.build/audit2930-full`.

This review changed tests and documentation only. No live port, reset, flash or CAN operation occurred.
