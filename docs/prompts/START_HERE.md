# Assign a CL86-C work package

## Software completion queue

For the current host pass choose **`docs/prompts/software_completion`**
in AgentCore 0.8.1. Use [the manifest](software_completion/SEQUENCE.json)
and [progress](software_completion/PROGRESS.md). Start with SC01 on a
fresh queue. Select **Only the next prompt** for SC01 alone.
**Choose prompts** initially selects every open prompt. Clear unrelated
selections and confirm the displayed paths before starting.
Read [the stage rules](software_completion/README.md) on
every work or review turn. Keep the driver queue and scheduled wrapper
stopped. The [runner rules](#agentcore-in-vs-code) below also apply to
this folder, including the temporary remote CI deferral. In 0.8.1
the local marker for `docs/prompts/driver` does not apply to the
software folder. Follow the project deferral explicitly while the
workflow is disabled. Neither queue may enable or dispatch disabled CI.
Verify which extension version VS Code has registered. A retained 0.8.1
folder can pass the loader check while the editor registers 0.9.0.
Use the project version for unattended work. A direct session can run
one assignment while the extension version is being reconciled.

For one direct implementation session use this assignment, replacing
SC01 with the chosen stage ID on later turns.

```text
Execute only SC01 in docs/prompts/software_completion/SEQUENCE.json.
Follow AGENTS.md, docs/prompts/COMMON.md and the queue README.md.
Verify prior work, implement the named host scope, check it independently,
update its report and progress, and sync verified changes on main.
Use retained evidence only for device behavior. Stop after this stage.
```

To revise the plan without executing it, use the
[dedicated planning prompt](SOFTWARE_COMPLETION.md).

## Driver package selection

Pick a row from [progress](driver/PROGRESS.md). [Driver packages](driver/README.md)
are the execution scope. Bare numbers in older reports refer to the
[version 2 archive](archive/v2/README.md).

## Scheduled Codex (AgentLoop)

The scheduled task `AgentLoop-MotorControl-CAN` is disabled. It stopped
during P1 delivery before P2 started. A direct session finished delivery,
independent review and host acceptance on 26 December 2026. See the
[P1 report](../reports/P1.md) and [progress row](driver/PROGRESS.md)
published in `55e6532c`. Keep the old runner stopped during AgentCore runs.

The [manifest](driver/SEQUENCE.json) keeps the seven unfinished packages in order.
The [P7 report](../reports/P7.md) holds the completed coverage inventory.
Only P1 has `"archived": true`. The checker
requires the exact sentence `Host pass recorded.` and a linked report
in its evidence cell. Missing physical measurements keep P1 Partial.
Run `python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`
and `git diff --check` when changing the queue. Verify the staged artifacts
with `python scripts/check_promptset.py --check-git-ref INDEX` and sync the
checked change on `main` before starting AgentCore.

This flag keeps the earlier unfinished P1 review from resuming automatically.
It grants no device qualification. If P1 needs another review, remove the
flag with the queue stopped and update the evidence row. Remove the host
pass sentence if new findings invalidate that pass.

## AgentCore in VS Code

Both queues have a temporary remote CI deferral. While the verification
workflow is disabled for this prompt set, record the exact implementation SHA
and deferred checks. Preserve known failures and run all local checks and
reviews. Do not trigger or wait for disabled jobs or report them as passed.
This deferral alone does not require `CI_PENDING`. At prompt set completion
the lead handles the return to normal verification and checks the final revision.

1. Use AgentCore 0.8.1 on a clean `main` synchronized with `origin/main`.
   Check that the scheduled task has stopped. AgentCore commits all changes
   after a session, including interrupted work. Keep runner logs outside Git.
2. Select **AgentCore: Run Prompts** and choose the assigned folder.
   For a full driver package choose **docs/prompts/driver**.
   Read [Next ready](driver/PROGRESS.md#next-ready) or the
   [software stage table](software_completion/PROGRESS.md) before selecting work.
   **All remaining** includes blocked prompts. Use **Choose prompts** to
   select the independent packages in manifest order while a prerequisite
   remains unavailable. Leave the blocked item in the manifest and preserve
   its review history. Keep optional
   products and archives outside this run.
3. Follow the [package instructions](driver/README.md#running-one-package)
   or [stage instructions](software_completion/README.md#select-one-stage)
   for that folder.
   Use host tests, compile-only builds and retained captures. Leave port
   access, flashing, live CAN and motion to a separately attended session
   under the [bench rules](COMMON.md#current-bench-rules).
4. Check **Output → AgentCore** for the session, commit and push result.
   On restart, the latest AgentCore commit for a prompt takes precedence
   over that folder's `PROGRESS.md`. Review unfinished work from the
   saved base, preserving checks that still apply.

## Review results

Before long checks, give one cumulative `CHECKPOINT:` line of up to 700
characters with evidence paths, completed checks and remaining work.
Keep the durable record in the assigned stage or package report. End each AgentCore review
with exactly one applicable result on its last line.

| Final line | When to use it |
| --- | --- |
| `RESULT: INCOMPLETE: <reason>` | A local defect or check still needs work. Give one actionable reason. AgentCore allows up to three review attempts per run. |
| `RESULT: BLOCKED: <reason>` | Independent work is finished and an external prerequisite is missing. Specify the exact fixture, measurement or access needed. AgentCore commits locally and stops. |
| `RESULT: CI_PENDING` | Normal CI policy applies, all local requirements passed and this step requires post-push CI under [project policy](../../AGENTS.md#ci-and-local-verification). The temporary deferral alone does not require this result. |
| `RESULT: COMPLETE` | For a software stage, satisfy its host exit and link [its report section](software_completion/README.md#record-the-result). For a driver package, satisfy every [package exit criterion](driver/README.md#when-to-stop) and link its report and bench evidence. |

With pushes enabled, check the actual pushed revision. For pending CI,
verify all required jobs on the displayed SHA before selecting **Record
CI pass**. Use **Review fixes** for a confirmed failure. A successful push
alone provides no test evidence. After a blocker or exhausted reviews,
resume that package when ready or select independent work manually.
Check any local commits and synchronization before switching tasks.

## One package in a direct session

```text
Execute P4 from docs/prompts/driver/README.md in this checkout. Read AGENTS.md,
docs/prompts/COMMON.md, docs/prompts/driver/PROGRESS.md and the selected
package. Reuse earlier measurements after checking their fixture and scope.
Check primary sources and the actual installed API. Run the package's
checks, document findings and unresolved measurements, commit and sync
verified work on main.
Stop after the assigned package. Leave consumer policy and optional
platforms outside the driver milestone.
```

Replace P4 with the requested ID. Use the [P7 inventory](../reports/P7.md)
to locate the relevant evidence.

## Full driver milestone

```text
Execute the unfinished driver packages in docs/prompts/driver/SEQUENCE.json order.
Apply AGENTS.md and docs/prompts/COMMON.md. Start with the actual outstanding
work in docs/prompts/driver/PROGRESS.md. Continue independent checks when
a fixture is missing.
Ask for physical actions only when needed. Keep unverified capabilities
closed. Record exact device, revision, observations and remaining gaps.
Commit and sync verified increments on main. End with the P8 handoff,
including the exact feature set usable by the consuming firmware.
```
