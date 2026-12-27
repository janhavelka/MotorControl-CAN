# Delegation and model selection

The user authorizes subagents and model selection according to task complexity. Use them when independent work or an independent review will improve the result. The lead remains responsible for the integrated code, evidence and final answer. Routine commits/pushes are authorized under root AGENTS; delegation does not expand the implementation scope or authorize hardware activity, release publication or sibling edits.

OpenAI's multi-agent guidance recommends bounded independent tasks and warns that dependent work or shared edits can make delegation less useful. Its reasoning guidance distinguishes routine work from hard design/debugging and advises checking the effort values each model supports. The project policy below applies those principles to this library; it is an engineering choice, not a model benchmark. Sources checked 2026-10-23: [multi-agent guidance](https://developers.openai.com/api/docs/guides/responses-multi-agent) and [reasoning guidance](https://developers.openai.com/api/docs/guides/reasoning).

## Choose from the running environment

Inspect the models, reasoning options, concurrency limits and context-sharing rules actually exposed by the agent runtime. Do not guess an identifier, change the user's global configuration or install a tool merely to obtain a preferred model. If model overrides are unavailable, inherit the available model and keep the same task boundaries and review standard. State the fallback in the stage report; it does not block otherwise executable work.

Use a normal coding model for work with a settled contract, such as a
focused implementation, test, example or link check. Use stronger reasoning
for conflicting vendor evidence, ownership, timing or uncertain motor effects.
Ask an independent reviewer to check state changes and side effects. The lead
resolves disagreements using original sources and observable tests. Leave
unmeasured firmware behavior open.

If an override requires a fresh context, give the agent a complete bounded brief. Do not combine an override with an incompatible full-history option. Never claim to have changed the current lead model when the runtime only permits child-model selection. Keep parallelism within the actual session limit; there is no requirement to use every slot.

## Task brief and handoff

Each delegated task receives this information in one readable brief:

```text
Goal and prompt: one concrete result and why it is needed
Read first: applicable AGENTS, COMMON, CONVENTIONS, active prompt and its named sections of DOCUMENTATION,
            MAINTAINABILITY and relevant evidence
Scope: owned files or read-only review; files another agent owns
Contract: selected names/types, prerequisites, unresolved facts
Sources: sibling paths/revisions and exact vendor IDs/pages to verify
Checks: focused commands and expected observable behavior
Output: changed files or findings with source locations, checks,
        remaining uncertainty and conflicts needing lead decision
Limits: same promptset branch; no worker Git mutations/sibling edits/hardware/
        release publication; preserve concurrent work
```

An independent reviewer should receive the contract and changed files, not instructions to endorse the author's conclusion. Ask for a failing scenario, a source contradiction or a missing acceptance condition. Return “no findings” when supported; do not invent issues to justify delegation. Short investigations return findings rather than unnecessary new report files.

Assign disjoint paths before concurrent edits. The lead owns shared contracts,
headers, schema and catalogue generation, test registration and command
inventory. Keep the generator and its output with one owner. All agents use
the same checkout on `main`. Workers report overlap immediately and leave
Git writes to the lead or active runner. They never create branches, worktrees
or remotes, or alter another contributor's changes.

Read-only research can proceed while an implementer works, but dependent edits wait for the shared contract. A subagent may propose further delegation; it must respect the same scope and shared concurrency limit. Avoid nested delegation for small tasks. When a worker finishes, inspect its actual diff/output and run affected integration checks against the combined result. A worker's passing test does not prove the final tree passes.

In direct sessions the lead reviews the staged diff, commits and syncs
each verified change under the [Git workflow](../../AGENTS.md#git-workflow).
Only the [scheduled P1 handoff](START_HERE.md#scheduled-codex-agentloop)
used a private list of checked paths and next phase.
In AgentCore sessions the runner owns Git writes and the queue. Use
distinct review scopes and keep delegation one level deep. Preserve valid
review evidence for unchanged work. Report the checks due on changed inputs
and identify any CI check still due after the push.

## Prompt-specific work split

Split work within the [assigned step](driver/README.md). Use the
[progress row](driver/PROGRESS.md) to identify prior evidence and the
next check. The following examples leave one owner for each decision.

| Scope | Independent review or implementation | Lead responsibility |
| --- | --- | --- |
| Host work | Reproduce the assigned case and challenge the proposed fix or verdict | Check prerequisites, integrate changes and verify the host exit |
| P7 inventory checks | Compare source pages, ledger keys, call sites and test assertions | Reconcile ownership, coverage claims and generated files |
| P1, P2, P5, P6 | Review admission, stop paths, reference validity and physical evidence | Resolve state transitions and uncertain effects |
| P3, P4 | Test mapping, binding, timing and partial failures | Protect route ownership, retirement and restoration |
| P8 | Build isolated consumers and check examples and exclusions | Verify integrated behavior and CI on the exact candidate |

Keep one operator on the active bench. Other agents may review retained
captures and run host tests. Record each assignment, model and effort when
known, owned paths, checks and result briefly in the
[host step's report section](driver/README.md#record-the-result) or
[qualification report](driver/README.md#running-one-package).
A solo review can use the same report.
