# Assign a CL86-C work package

Pick a row from [progress](driver/PROGRESS.md). [Driver packages](driver/README.md)
are the execution scope. Bare numbers in older reports refer to the
[version 2 archive](archive/v2/README.md).

## Scheduled Codex (AgentLoop)

The Windows task `AgentLoop-MotorControl-CAN` runs one phase per turn.
Use [the driver manifest](driver/SEQUENCE.json) and the evidence column
in [progress](driver/PROGRESS.md). Skip `COMPLETE` rows and rows with the
exact sentence `Host pass recorded.` Take the first remaining package.
The private handoff uses the digit in the package ID, so 1 means P1.
Never schedule an archived prompt or optional platform from this queue.

- **b** covers assessment and delivery. Finish the available host work in
  tested increments. Keep the same phase while delivery remains.
- **c** covers independent review, fixes and repeat checks. Check the
  entire package against its exit criteria, including earlier checkpoints.
- **d** checks the committed source, required CI and evidence. Keep fixes
  separate from the final report. Record the exact remaining measurement,
  fixture or external blocker in the report. If all available work has
  passed review and verification, add `Host pass recorded.` to that row
  and link the report. Keep the state Partial or Blocked for unresolved
  criteria. Only [full evidence](driver/README.md#when-to-stop) permits
  `COMPLETE`.

The private completion marker counts the scheduled host pass for pacing.
Start the next eligible package at b, or use idle after the last pass.
To reopen work when evidence changes, remove the sentence from the affected
row, reopen its state if needed and align the private handoff with the
first eligible package at b while the task is stopped.

Use read-only Git commands. The wrapper fetches, checks the requested paths,
commits and syncs verified changes on main. Record any outstanding CI and
check receipts against the exact pushed commit. Keep task files and logs
outside Git. Never run two queues against the same checkout. Scheduled
turns use host tests, compile-only builds and retained captures. Leave
ports, flashing, live CAN and motion to a separate attended session.

## AgentCore in VS Code

1. Use a checkout on `main` with the intended upstream and no unrelated
   edits. AgentCore commits all changes after each session, even on timeout.
2. Select **AgentCore: Run Prompts** and choose **docs/prompts/driver**.
   Choose the next prompt, pick a subset or select all remaining prompts.
   The [manifest](driver/SEQUENCE.json) starts with P7. The optional
   product folders are separate queues.
3. Start with P7 for the inventory. For physical work check the fixture
   column in the [driver index](driver/README.md) before scheduling.
   AgentCore runs without interactive questions. An unavailable physical
   step can leave a review incomplete. In 0.6.1 the default limit is
   three incomplete reviews. At the limit the runner stops. Resume the
   same prompt when the missing evidence is ready
   or choose another independent prompt manually.
4. Check **Output → AgentCore** for the session and Git result. Check the
   [progress table](driver/PROGRESS.md) for the actual qualification scope.
   Verify required CI against the commit that the runner pushed.

## One package in a direct session

```text
Execute P7 from docs/prompts/driver/README.md in this checkout. Read AGENTS.md,
docs/prompts/COMMON.md, docs/prompts/driver/PROGRESS.md and the selected
package. Reuse earlier measurements after checking their fixture and scope.
Check primary sources and the actual installed API. Run the package's
checks, document findings and unresolved measurements, commit and sync
verified work on main.
Stop after the assigned package. Leave consumer policy and optional
platforms outside the driver milestone.
```

Replace P7 with the requested ID. P7 opens the coverage inventory. A later
package can update its own evidence without repeating P7.

## Full driver milestone

```text
Execute the eight driver packages in docs/prompts/driver/SEQUENCE.json order.
Apply AGENTS.md and docs/prompts/COMMON.md. Start with the actual outstanding
work in docs/prompts/driver/PROGRESS.md. Continue independent checks when
a fixture is missing.
Ask for physical actions only when needed. Keep unverified capabilities
closed. Record exact device, revision, observations and remaining gaps.
Commit and sync verified increments on main. End with the P8 handoff,
including the exact feature set usable by the consuming firmware.
```
