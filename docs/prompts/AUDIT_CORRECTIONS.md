# Resolve the four remaining host audit findings

When assigned this file, implement **S03, S61, C-10 and R-09** in one session.
Spawn subagents, reproduce the defects, make the corrections, audit your own
changes and get an independent review of the integrated diff. Complete the
verification and handoff below. This is a standalone assignment. Leave the
eight driver packages, their sequence, runner configuration and queue
position alone.

Start from the [26 December review](../audit/2026-12-26_finding_review.md),
especially the [host probes](../audit/2026-12-26_finding_review.md#host-probes)
and [historical residuals](../audit/2026-12-26_finding_review.md#remaining-historical-issues).
The probes used `7dd59092`. Recheck current code before editing. If a fix has
landed, prove it with the same acceptance cases and fill any coverage gap.
Do not reset to the old revision. Keep the hyphens in the November IDs.
Other audit rows, optional products and physical qualification stay with
their existing owners.

## Establish the baseline

1. Read the parent Projects instructions, [AGENTS.md](../../AGENTS.md),
   [prompt index](README.md), [COMMON](COMMON.md), [CONVENTIONS](CONVENTIONS.md),
   [DOCUMENTATION](DOCUMENTATION.md), [MAINTAINABILITY](MAINTAINABILITY.md),
   [DELEGATION](DELEGATION.md), [MULTIDRIVE](MULTIDRIVE.md),
   [architecture decision](../multidrive_decision.md) and
   [communication rules](../communication_practice.md). Check
   [driver progress](driver/PROGRESS.md) and relevant sections of
   [P2](driver/P2_motion.md), [P5](driver/P5_faults.md) and
   [P8](driver/P8_handoff.md) for existing obligations.
2. Record branch, upstream, starting SHA, recent commits, staged and unstaged
   changes and untracked paths. In a direct session fetch, inspect incoming
   changes and fast-forward only when safe. Stay on `main` tracking
   `origin/main`. Preserve concurrent work. Check for an active writer before
   editing, particularly a runner that stages the whole checkout. Keep
   working on independent read-only checks if writes overlap. No branches,
   worktrees, stashing, resets, history rewrites or release actions.
3. Inspect the [workflow](../../.github/workflows/verify.yml),
   [verifier](../../scripts/verify.py), [test registration](../../test/CMakeLists.txt)
   and [verification guide](../verification.md) before implementation. Record
   the local tool versions and any existing failures separately.
4. Refresh HEAD and dirty state for `../MotorControl-RS`. Check
   `include/MotorControlRS/Axis.h` (`PositionRequest`), `src/Axis.cpp`
   (`preparePosition`), `test/axis_test.cpp` (`testRounding`,
   `testFactorsAndOrigins`) and `examples/common/RtuBusOwner.cpp`
   (`admitUrgent`, `collect`). For ownership, check only
   `../FieldCore-node/src/devices/rs485_motor/Rs485MotorModule.cpp`
   (`startMotor`, `takeMotorResult`) and that checkout's HEAD and dirty state.
   Follow the repository's unchanged-since rule. Record the path, symbol
   and behavior adopted or rejected. Keep siblings read-only.

Use native tests with fake transports and compile-only firmware builds.
No port access, flashing, live CAN or motion. Preserve bounded C++11 core
code, caller-owned state,
one bus owner, service budgets and uncertainty after unconfirmed writes.
Do not add retries, automatic transmissions, resets or rearming. No new
device claims are needed. Reopen original sources under the evidence rules
if a change depends on one.

## Delegate before editing

Inspect available models, reasoning options and slots. Spawn these workers
with the [delegation brief](DELEGATION.md#task-brief-and-handoff). Use waves
if needed. Give them the contracts below, separate ignored build directories
and read-only Git access on this checkout. Only the lead coordinates shared
edits. Agree on any required interfaces before workers depend on them.

| Worker | Task | Exclusive edit scope |
| --- | --- | --- |
| Axis | S03 and R-09 | `src/Axis.cpp`, `test/axis_test.cpp`, `test/position_parameters_test.cpp` |
| Records | S61 | `examples/common/ProbeConsoleRecords.cpp`, `test/record_console_test.cpp`, `test/multi_axis_console_test.cpp`, `test/bench_console_test.cpp` |
| Reads | C-10 | `examples/common/ProbeApp.cpp`, `test/probe_app_test.cpp`, `test/device_evidence_test.cpp` |

The lead owns shared headers, `examples/common/ProbeConsole.cpp`,
`test/probe_console_test.cpp`, other consumers, schemas, docs, test
registration and integration. Workers
must report conflicts before expanding scope. Ask for the failing input,
observed result, changed paths, focused commands, outcomes and remaining
risks. Run regressions against the original behavior before fixing it where
possible. R-09 can pass on both revisions. If delegation is unavailable,
record the limitation, perform the tasks serially and identify any missing
independent review.

## S03 · Preserve zero displacement for an equal wrapped orientation

Read the [axis contract](../axis_contract.md) and
[baseline matrix](../backlog.md#s03-equal-wrapped-orientation). Trace
`preparePosition`, `wrapped`, `finishPrepared`, `approximatePosition` and
`validatePreparedTarget` in [Axis.cpp](../../src/Axis.cpp). At reference
33554433, positive polarity and 433/1000 turns, SHORTEST can accept
33554432. Both distances were zero. A direction check alone misses this.

- Detect zero displacement in exact wrapped arithmetic before quantization.
  Accept only an effective endpoint equal to the original native reference.
  If rounding would move it, return `AxisError::AMBIGUOUS` with the caller's
  output byte-for-byte unchanged. Preserve earlier validation errors. Use
  an exact comparison such as `compareFloatInteger`. Casting the reference
  to float or double can lose the distinction. Avoid epsilon tests.
- Keep small nonzero paths, direction reversal checks, half-turn ties,
  origins, range, tolerance, time and generation validation intact.
  Approximate radians also call `finishPrepared` before setting
  `exactArithmetic` false. Keep that path separate.
- Extend [axis tests](../../test/axis_test.cpp) beside
  `wrappedFloatRoundingReversal`. Use a qualified zero origin, 1000 command
  increments per motor turn, fresh stationary ACTUAL reference, absolute
  wrapped MOTOR turns, `Rational(polarity * (reference % 1000), 1000)` and
  tolerance 2. Cross both signs of 33554432, 33554433, 33554435 and 33554436
  with both polarities and POSITIVE, NEGATIVE and SHORTEST. Keep the signed
  remainder. Assert each result independently of the production helper.

| Representation | Observed on the review baseline | Required for these 48 cases |
| --- | --- | --- |
| BINARY32 | 12 shifted by one, 12 refused, 24 exact | 24 exact at ±33554432 and ±33554436, 24 atomic refusals at ±33554433 and ±33554435 |
| INTEGER | 48 exact | 48 exact |

Use `Saved<PreparedTarget>::unchanged` for refusals. Check accepted targets
through revalidation, including a stale witness. Keep nonzero, tie and
radian controls. Exercise integer precision beyond 2^53 where the input
contract permits it. These are preparation results only.

## S61 · Discard only the selected local record after a node restart

Trace [record dispatch](../../examples/common/ProbeConsoleRecords.cpp),
`ProbeConsole::attachMotion`, `selectedMotion`, [ProbeMotion](../../examples/common/ProbeMotion.cpp)
(`showRecord`, `dropRecord`) and the [record contract](../cli_contract.md#measured-records-prompt-58).

1. In [ConsoleRig](../../test/record_console_test.cpp) load the velocity
   record through the console. Inject a one-byte boot-up frame on `0x701`
   with data byte zero at the current controller epoch. Service once, read
   `owner.nodeEpochs` and select the refreshed target in the app. Leave the
   motion attachment at generation 11 while selection reaches 12. Prove the
   original `record drop velocity` returns
   `axis_id_of_an_attached_axis_required` and leaves the slot populated.
2. Give only a valid `record drop SLOT` a local lookup. With a selection,
   require exactly one registered attachment for that nonzero logical axis
   on this owner, `sameBinding` including the full endpoint and binding and
   configuration generations, and both matching SDO COB-IDs. Only node
   generation may differ. Never fall back from an explicit mismatch to a
   sole attachment, first match, CRC or node address. Without a selection,
   preserve the existing sole-attachment rule. Keep `selectedMotion()` strict.
3. Use `showRecord` for the previous ID and `dropRecord` for the mutation.
   Assert the previous ID and empty state in both human and JSON replies,
   then `record_slot_empty` on repeat. Cover a loaded record and a formerly
   bound record after invalidation. Verify other slots, other axes, stored
   bytes, selection, pending operations, retained results and independent
   disarm holds are unchanged. Assert zero extra sends and storage callbacks.
4. Test wrong axis, route, endpoint, generations other than node, missing
   selection with multiple attachments and duplicate registration refusal.
   Prove stale load, show, use, save, restore and motion still fail closed.
   Extend the [bench test](../../test/bench_console_test.cpp) that calls
   `BenchConsole::disarmAxis`. Drop through the console and prove only the
   record hold clears. Retained work must still block disarm. No implicit
   cleanup, retarget, requalification or recovery. Leave S62's fresh-limit
   requirement and the [pause005](../bench/20261210-attended/README.md)
   hardware question open.

## C-10 · Preserve why the owner refused a read

Trace [ProbeApp](../../examples/common/ProbeApp.cpp) from `requestAt` through
`service`, `readEvidence` and release. Compare
[BusAdmission](../../adapters/owner/CanBusTypes.h),
[CanBusOwner::admit](../../adapters/owner/CanBusOwner.cpp), the portable
`advanceRead` contract, `DeviceEvidence.cpp` and
[console result retention](../../examples/common/ProbeConsole.cpp).
A local operation reservation can succeed before a field is submitted.
Today a later refusal other than `RESULTS_FULL` becomes `INVALIDATED` and
the diagnostic loses the cause. The old multi-axis allegation is closed.

- Retain the exact typed owner refusal and failed field or step with the
  affected read. Use bounded, copied application evidence with explicit
  presence and checked access. An absent value must leave the caller's
  output unchanged. Keep owner types out of the installed core.
  Preserve the portable terminal contract and document any coarse outcome.
  Surface the precise reason in human and JSON terminal output and retained
  `result ID`, including lookup in the other format. Copy it before release.
  Verify consumers, field capacity and parsing. Do not truncate silently.
- Keep a refused field separate from earlier completed transfers. Preserve
  their history and uncertainty without presenting a previous response as
  the failed field's evidence. No owner request ID, SDO completion, abort,
  transmission, retry or node miss arises from this refusal. Failed
  release or replacement must preserve evidence. Successful release and
  the next read must not leak it. Retained console results keep their copy.
- Preserve `ACCEPTED` behavior and bounded `RESULTS_FULL` waiting under the
  original deadline without eviction or busy loops. Deadline equality stays
  `DEADLINE`, stale identity stays `INVALIDATED` and withdrawal stays
  `CANCELLED` in the existing order. None fabricates an admission reason.
  Keep service budgets, supervisor accounting and sequence ownership intact.
- Drive the real owner with fake transport in [probe_app_test.cpp](../../test/probe_app_test.cpp). Try
  `NO_LISTENER` after another node's TX lifetime expires, `INHIBITED`
  during outstanding non-reset NMT retirement, `INVALID` for fresh Stopped
  state and `IDS_EXHAUSTED` at the last serial. Check actual reachability
  against current code. Prove distinct reasons, a later-field refusal,
  full results then space or deadline, cancellation, stale selection and a
  successful subsequent read. Cover supervised and ordinary reads. Do not
  manufacture `EXPIRED` by bypassing an earlier cutoff. Extend
  [retainedReadCorrelation](../../test/probe_console_test.cpp) through lookup.
  Assert send counts, IDs, retained evidence and health effects.

## R-09 · Make the shared conversion vectors explicit

Compare the [November disposition](../audit/2026-11-15_auditor_disposition.md)
and [prompt audit](PROMPTSET_AUDIT.md) with the live RS tests.
In [position_parameters_test.cpp](../../test/position_parameters_test.cpp)
inspect `request` and both setups in `commonIntentVectorsAndOriginParity`.
RS defaults to relative and CAN to absolute. Matching numbers at zero origin
can hide different intent.

- Spell out units, frame, absolute or relative intent, wrapping, path, tie,
  basis, reference policy, generation, rounding, quantization allowance and
  approximation policy in the relevant fixtures. Set scale, provenance,
  polarity and origin explicitly. Supply a fresh matching reference where
  required. Check existing velocity vectors for explicit rate units and
  tolerances. Distinguish turns/minute from steps/second.
- Keep the 90-degree checks at 3200 increments/turn and gear ratio 5/2.
  Expect +800 motor, +2000 load and −2000 with reversed polarity. At origin
  1, nearest-even rounds absolute half a step to 2 and relative half a step
  to delta 0 with endpoint 1. Retain the signed error assertions at both
  ±1000000 limits. Add an equivalent relative vector or describe precisely
  which conversion is shared. Keep production defaults and both libraries'
  representations unchanged for R-09.

## Verify the combined checkout

Use the repository root. Adjust job counts and choose unused build paths.
Check `ctest -N` for every expected registration. A filter matching some
tests cannot establish that the others ran. Run affected groups for each
change and the full verifier on the integrated tree.

```powershell
cmake -S . -B .build/audit-focus -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_CXX_FLAGS=-Werror
cmake --build .build/audit-focus --parallel 6
ctest --test-dir .build/audit-focus -N
ctest --test-dir .build/audit-focus --output-on-failure --no-tests=error -R '^(axis|units|position_parameters|move_angle|velocity)$'
ctest --test-dir .build/audit-focus --output-on-failure --no-tests=error -R '^(probe_records|record_console|multi_axis_console|bench_console|motion_console)$'
ctest --test-dir .build/audit-focus --output-on-failure --no-tests=error -R '^(probe_app|probe_console|console_protocol|device_evidence|reads|axis_session|supervised_transfer|can_bus_owner|can_bus_recovery|can_bus_health|sdo_reconciliation)$'
python -B scripts/check_promptset.py
python -B scripts/check_repository.py
python -B scripts/generate_lichuan_objects.py --check
python -B scripts/check_lichuan_operations.py
python -B scripts/verify.py --mode full --compiler gcc --jobs 6 --build-dir .build/audit-full
git diff --check
```

Check exit codes individually. Inspect the full summary, Python contracts,
generated files, isolated package consumers, examples, API inventory and
strict Doxygen 1.13.2 results. Run the workflow's Clang and Linux sanitizer
checks where supported. For shared example changes reproduce the workflow's
`python -B scripts/check_firmware.py --target TARGET --build-dir DIR`
commands in separate environments and short, distinct output paths. Include
Arduino S3 (`arduino`, PlatformIO 6.1.19), ESP-IDF 5.5.5 S3 (`idf`), S2 bench
(`s2`) and other affected variants and consumers. Run the strict
`check_stack.py` workflow command with the actual S3 and S2 compile databases.
Record unavailable tools and the exact gates still due. Investigate failures,
retain evidence and rerun affected checks after fixes. Never weaken a test,
timeout, threshold, dependency pin or workflow to get a pass.

## Audit yourself and finish

1. Read the integrated diff against the starting SHA, including uncommitted
   and new files. Trace each public entry to its observable output. Try to
   disprove the fix with a negative reference, a stale selection sharing a
   node number, a refused second field after a successful first one and a
   changed request default. Check failure atomicity, ownership, deadlines,
   uncertainty, bounded output and absence of unintended traffic.
2. Spawn a fresh read-only reviewer who wrote none of the changes. Give them
   the starting SHA, contracts, changed paths and test commands. Ask for
   counterexamples and missing coverage with file, symbol, severity, trigger
   and expected versus actual behavior. Accept a supported no-findings
   result. Resolve each objection against code and tests, rerun affected
   gates and have corrected paths reviewed again. Report any open objection.
   Do not mark an ID complete while a blocking finding or required test
   for that ID remains unresolved.
3. Update affected headers, guides, README, CHANGELOG, examples and CLI or
   API inventories alongside the changes. Revise the current
   [backlog](../backlog.md) and relevant progress or coverage claims only
   where evidence changed. Preserve dated audits, vendor snapshots and
   bench evidence. Keep a concise `docs/reports/audit_corrections.md` with
   one row per ID giving baseline, root cause, correction, regression,
   result and remaining limits. Include sibling checks, worker assignments,
   models and effort when known, self-audit and independent review outcomes.
4. Follow the [Git workflow](../../AGENTS.md#git-workflow) throughout. In
   direct sessions review explicit staged paths and hunks, run
   `git diff --cached --check`, commit and sync each coherent verified
   checkpoint. Fetch again and compare HEAD with the upstream tip. Verify
   required milestone CI on the exact final commit. In an AgentCore session
   that reserves Git writes, leave all Git writes and queue actions to the
   runner. Apply the [runner rules](START_HERE.md#agentcore-in-vs-code)
   and [review protocol](START_HERE.md#review-results) only where applicable.
   Record disabled or deferred jobs separately from passed checks.
5. Return the four dispositions, checks run, exact commits and sync state
   or runner handoff, remaining changes, blockers and next verifiable steps.
   Finish independent work even if one check is blocked. Claim only verified
   host behavior. End this assignment without starting another package.
