# Run one CL86-C completion step

## Select one step

Use **`docs/prompts/driver`** for both phases. Start at
**[Next ready](driver/PROGRESS.md#next-ready)**. The [manifest](driver/SEQUENCE.json)
sets the order. Reuse the [step 01 review](../reports/residual_software_audit.md#01)
where its evidence still applies. Follow the [shared rules](driver/README.md#select-one-stage)
on every work and review turn.

- **07–19** continue [host work](driver/PROGRESS.md#host-work). Steps
  01–06 are complete. Read their linked reports for earlier inputs. Step 18
  reviews the integrated changes. Step 19 prepares the scoped candidate.
- **20–26** retain [driver qualification](driver/PROGRESS.md#driver-qualification).
  Each package has its own exit. Step 20 still requires measurements
  despite its accepted P1 host pass. Step 26 needs two-drive evidence
  for its supported scope and exact-commit CI.
- Use the **filename** to select a step. The queue starts at 07 and
  AgentCore omits archived step 20. Package keys such
  as P5 and numbers in [v2 records](archive/v2/README.md) keep their
  original meanings. Check the [earlier paths](driver/README.md#earlier-paths)
  for previous work. Start a fresh selection after migration. Do not
  resume a saved selection of the former paths.

For one direct host session use this assignment, replacing 07 with the
chosen step on later turns.

```text
Execute only step 07 from docs/prompts/driver/SEQUENCE.json.
Follow AGENTS.md, docs/prompts/COMMON.md and docs/prompts/driver/README.md.
Verify prior work, implement the named host scope, check it independently,
update its report and progress, and sync verified changes on main.
Use retained evidence only for device behavior. Stop after this step.
```

To revise the plan without launching it, use the
[dedicated planning prompt](SOFTWARE_COMPLETION.md).

## Scheduled Codex (AgentLoop)

The scheduled task `AgentLoop-MotorControl-CAN` is disabled. It stopped
during P1 delivery before P2 started. A direct session finished delivery,
independent review and host acceptance on 26 December 2026. See the
[P1 report](../reports/P1.md) and [progress row](driver/PROGRESS.md)
published in `55e6532c`. Keep the old runner stopped during AgentCore runs.

The [manifest](driver/SEQUENCE.json) keeps the seven packages at 20–26.
The [P7 report](../reports/P7.md) holds the completed coverage inventory.
P1 is the only archived numbered step. The checker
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

Check the version registered in the window that will run the queue.
An old extension directory can remain after an upgrade. To keep another
project's version, install the verified 0.8.1 VSIX in a separate VS Code
user data directory and extensions directory. Use the same `--user-data-dir`
and `--extensions-dir` for installation, `--list-extensions --show-versions`
and opening the checkout. Separate user data directories have independent
locks and account preferences. Check **AgentCore: Show Runner Status** in the
previous window first. Keep a single owner of this checkout.

The archived [CI handoff](driver/CI.md) tells AgentCore to defer remote CI
throughout the plan, including earlier CI-only checkpoints. Record the exact
implementation SHA, deferred checks and known failures. Run all local checks
and reviews. Do not trigger or wait for disabled jobs or report them as
passed. External blockers still stop the queue. The lead handles the return
to normal verification and checks the final revision.

1. Use AgentCore 0.8.1 on a clean `main` synchronized with `origin/main`.
   Keep the scheduled task stopped. If a run owns this checkout, even while
   waiting for usage, let it finish before updating the checkout and making
   a fresh selection. AgentCore commits all changes after a session, including
   interrupted work. Keep runner logs outside Git.
2. Select **AgentCore: Run Prompts** and **docs/prompts/driver**. A fresh
   window can discover several optional plans. **Open Next Prompt** needs
   a previous folder choice in this checkout. Confirm
   the manifest is present. The 19 selectable files start at `07_homing.md`.
   The last host file is `19_candidate.md`, followed by `21_motion.md`.
   Without a manifest the loader can discover every numbered file.
   Use **Only the next prompt** when the path matches **Next ready**.
   Stop if no host step is ready unless a package is explicitly assigned.
   **Choose prompts** initially checks every open item and can also rerun
   completed files. Clear all but the assigned file. Avoid **All remaining prompts**
   because it includes blocked packages and crosses the host boundary.
   Before **Run**, check the summary for one prompt, the assigned filename,
   `main`, pushes enabled and **Remote CI deferred**. If the selection is
   stale, cancel before starting and reload the folder.
3. Check required inputs before each procedure. Use **Choose prompts**
   for independent work after a blocker. Keep blocked entries and history
   intact. Follow [the step instructions](driver/README.md#select-one-stage).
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
| `RESULT: COMPLETE` | For a software stage, satisfy its host exit and link [its report section](driver/README.md#record-the-result). For a driver package, satisfy every [package exit criterion](driver/README.md#when-to-stop) and link its report and bench evidence. |

With pushes enabled, check the actual pushed revision. For pending CI,
verify all required jobs on the displayed SHA before selecting **Record
CI pass**. Use **Review fixes** for a confirmed failure. A successful push
alone provides no test evidence. After a blocker or exhausted reviews,
resume that package when ready or select independent work manually.
Check any local commits and synchronization before switching tasks.

## One package in a direct session

```text
Execute only step 24 (P4) from docs/prompts/driver/SEQUENCE.json in this checkout. Read AGENTS.md,
docs/prompts/COMMON.md, docs/prompts/driver/PROGRESS.md and the selected
package. Reuse earlier measurements after checking their fixture and scope.
Check primary sources and the actual installed API. Run the package's
checks, document findings and unresolved measurements, commit and sync
verified work on main.
Stop after the assigned package. Leave consumer policy and optional
platforms outside the driver milestone.
```

Replace 24 and P4 with the assigned step and package key. Use the [P7 inventory](../reports/P7.md)
to locate the relevant evidence.

## Full driver milestone

Use this only for an explicitly assigned direct qualification campaign.

```text
Execute the assigned driver packages from steps 20–26 in docs/prompts/driver/SEQUENCE.json order.
Apply AGENTS.md and docs/prompts/COMMON.md. Start with the actual outstanding
work in docs/prompts/driver/PROGRESS.md. Continue independent checks when
a fixture is missing.
Ask for physical actions only when needed. Keep unverified capabilities
closed. Record exact device, revision, observations and remaining gaps.
Commit and sync verified increments on main. End with the P8 handoff,
including the exact feature set usable by the consuming firmware.
```
