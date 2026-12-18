# Assign a CL86-C work package

Pick a row from [progress](PROGRESS.md). [Driver packages](driver/README.md)
are the execution scope. Bare numbers in older reports refer to the
[version 2 archive](archive/v2/README.md).

## One package

```text
Execute P7 from docs/prompts/driver/README.md in this checkout. Read AGENTS.md,
docs/prompts/COMMON.md, PROGRESS.md and the selected package. Reuse earlier
measurements after checking their fixture and scope. Check primary sources
and the actual installed API. Run the package's checks, document findings
and unresolved measurements, commit and sync verified work on main.
Stop after the assigned package. Leave consumer policy and optional
platforms outside the driver milestone.
```

Replace P7 with the requested ID. P7 opens the coverage inventory. A later
package can update its own evidence without repeating P7.

## Full driver milestone

```text
Execute the eight driver packages in docs/prompts/SEQUENCE.json order.
Apply AGENTS.md and docs/prompts/COMMON.md. Start with the actual outstanding
work in PROGRESS.md. Continue independent checks when a fixture is missing.
Ask for physical actions only when needed. Keep unverified capabilities
closed. Record exact device, revision, observations and remaining gaps.
Commit and sync verified increments on main. End with the P8 handoff,
including the exact feature set usable by the consuming firmware.
```
