# CL86-C qualification progress

**19 December 2026** · [Driver index](README.md) · [Scope](../README.md) · [Version 2 archive](../archive/v2/README.md)

Continue on `main` tracking `origin/main`. The driver plan replaces the
21 open assignments at `30b976e4`. Version 2 retains 57 completed, 17
partial and four pending verdicts. Superseding a prompt grants no support.
The [optional index](../optional/README.md) separates firmware policy and
additional platforms. The [audit at `057b896f`](AUDIT.md) is reflected in the
package instructions. The follow-up review of
`93de79fb` checked all 22 findings against the eight assignments. All
five invalid examples in finding 2 passed the original validators on
copies. The prompt checker now rejects incorrect allocations, mismatched
reports and bench links missing from the package report. The operation
checker ties the 193 read, 15 setting and 23 manual workflow claims to
reviewed API calls and registered tests. All four hardware counts remain
zero. No qualification status changed.

The AgentCore queue uses the [local manifest](SEQUENCE.json). Select
`docs/prompts/driver` as described in [START_HERE](../START_HERE.md).
The runner tracks reviews in Git. These rows track driver evidence.

## Next ready

Start with [P7's validator cases](P7_coverage.md#validator-acceptance).
The [address](../../reports/prompt_61.md#december-results) and
[alarm reset](../../fault_reference_actions.md#physical-cases) summaries
now distinguish the observations in [findings 8 and 13](AUDIT.md#confirmed-findings).
Verify new claims against the original records.
An unavailable switch fixture or bus recorder affects only the dependent tests.

| ID | Assignment | State | Existing evidence and next result |
| --- | --- | --- | --- |
| P7 | [Coverage](P7_coverage.md) | Partial | [Allocation](P7_coverage.md#inventory-at-30b976e4) checked for all 202 EDS entries and 53 manual keys. Verify the behavior each linked test covers and connect each claim to its consumer and capture. |
| P1 | [Enable and stops](P1_enable_stop.md) | Partial | [Shaft observations](../../bench/20261209-attended/README.md). Check admission by action and the standalone `605D` read. Resolve release cases and measure torque and movement after quick stop and reboot. |
| P2 | [Motion](P2_motion.md) | Partial | [Velocity record](../../records/lichuan_c_velocity_forward.md) closed. Check 8 December runs 019 and 025 separately, establish the S22 schedule and measure user-unit travel. |
| P3 | [Configuration](P3_configuration.md) | Partial | [Node 5 heartbeat](../../bench/20261210-attended/runs.zip) left activation unconfirmed. Verify route retirement and identity, heartbeat transitions and field retention. |
| P5 | [Faults](P5_faults.md) | Partial | [Reset inventory](../../reports/prompt_50_fault_evidence.json) reconciled with the full November ladder. Check standalone reads, a lost release reply, reference validity and recovery. |
| P4 | [PDO and synchronization](P4_sync.md) | Partial | [Both Shutdown experiments restored](../../bench/20261217-clocked/README.md#second-restoration). Test changed RPDO identifiers. Verify buffering and withdrawal before any common start. |
| P6 | [Homing and I/O](P6_homing_io.md) | Partial | [Input baseline and host tests](../../reports/prompt_77.md). Check both soft-limit orders and establish a first homing procedure. Switch, output and tuning evidence remains open. |
| P8 | [Handoff](P8_handoff.md) | Pending | [Minimal mode read](../../../examples/minimal_idf/README.md) builds. Check owner handoff and deferred TWAI submission, exercise the isolated consumer on both drives and publish the supported subset and exclusions. |

Use the [coverage guide](../../coverage.md), [backlog](../../backlog.md) and
[roadmap](../../roadmap.md) for cross-cutting issues. Update the linked evidence
when a result changes. Use `COMPLETE` only with links to the package report and the bench evidence.
AgentCore reads this exact uppercase state when it has no review commit.

## Source checks

- MotorControl-RS `86527f75` had unrelated prompt edits and two untracked
  example manifests. In `examples/common/RtuBusOwner.cpp`, keep
  `BusOwner::admitUrgent` separate from reply validation and uncertainty
  in `BusOwner::collect`.
- FieldCore-node `0b9b4d5f` was clean. In
  `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` protects an
  unread result and `takeMotorResult` copies it before release. Keep both
  rules in the consumer.
- MachineCore `bdffd01e` was clean. The “Physical joints and logical axes”
  section in `docs/motion-and-control.md` keeps transforms and group policy
  in the consumer. Its settling rules do not qualify drive feedback.
- AgentCore `556ff283` was clean, unchanged since the [prompt audit](AUDIT.md#consumer-and-runner-checks)
  at `057b896f`. Keep manual resume after the `src/run.js` `runPrompts`
  review limit.
