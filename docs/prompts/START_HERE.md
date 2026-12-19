# Assign a CL86-C work package

Pick a row from [progress](driver/PROGRESS.md). [Driver packages](driver/README.md)
are the execution scope. Bare numbers in older reports refer to the
[version 2 archive](archive/v2/README.md).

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
