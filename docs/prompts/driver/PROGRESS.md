# CL86-C qualification progress

**26 December 2026** · [Driver index](README.md) · [Scope](../README.md) · [Version 2 archive](../archive/v2/README.md)

Continue on `main` tracking `origin/main`. The driver plan replaces the
21 open assignments at `30b976e4`. Version 2 retains 57 completed, 17
partial and four pending verdicts. Superseding a prompt grants no support.
The [optional index](../optional/README.md) separates firmware policy and
additional platforms.

The [prompt checker](../../../scripts/check_promptset.py) rejects incorrect
allocations, mismatched reports and bench links missing from the package
report. The [operation checker](../../../scripts/check_lichuan_operations.py)
ties 194 read, 15 setting and 23 manual workflow claims to reviewed API
calls and registered tests. All four hardware qualification counts remain zero.

[Scheduled Codex](../START_HERE.md#scheduled-codex-agentloop) follows the
[local manifest](SEQUENCE.json). A recorded host pass lets the next package
start while physical evidence remains open. AgentCore has its own review history.

## Next ready

[P1](../../reports/P1.md) restored the signed halt option descriptor and
coverage table after the [objects failure](https://github.com/janhavelka/MotorControl-CAN/actions/runs/51851944623).
The wrapper passed 205 native tests on the repair. All five
[CI jobs](https://github.com/janhavelka/MotorControl-CAN/actions/runs/51859640620)
passed on `1e999b66`, including package and firmware builds.
Check the new release cases in the next wrapper receipt before package review.
Physical work includes the cancelled mode 1 word-seven trial,
mode 3 idle release and independent travel and torque measurements.
Keep the tested host changes separate from physical qualification. P5 retains the two U16 reads.
An unavailable switch fixture or bus recorder affects only the dependent tests.

| ID | Assignment | State | Existing evidence and next result |
| --- | --- | --- | --- |
| P7 | [Coverage](P7_coverage.md) | COMPLETE | [P7 report](../../reports/P7.md) accounts for 202 entries and 53 manual keys. [Node 1](../../bench/20261103T0118Z-identity1/rx.txt) and [node 2](../../bench/20261103T0118Z-identity2-b/rx.txt) returned one-byte versions and count 5. At inventory time P7 assigned signed `605D` to P1 and unsigned `2301` and `2302` to P5. |
| P1 | [Enable and stops](P1_enable_stop.md) | Partial | [P1 report](../../reports/P1.md) covers the verified signed `605D` read, stop admission and seven release experiments. [Shaft observations](../../bench/20261209-attended/README.md) leave S57 and S58 open. Check word-seven cancellation and mode 3 idle separately. Measure stop travel and holding torque after quick stop and restart. |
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

- MotorControl-RS `6b74f1ec` showed untracked local settings. The owner code is unchanged since prompt P1 at `f79b579c`.
  In `examples/common/RtuBusOwner.cpp`, keep
  `BusOwner::admitUrgent` separate from reply validation and uncertainty
  in `BusOwner::collect`.
- FieldCore-node `6663b1e7` had a local edit to `docs/guidelines/decisions.md`. In
  `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` protects an
  unread result and `takeMotorResult` copies it before release. Keep both
  rules in the consumer.
- MachineCore `ef49a854` was clean. “Physical joints and logical axes” in
  `docs/motion-and-control.md` is unchanged since `ab9ae01b`. Keep transforms
  and group policy in the consumer. Its settling rules do not qualify drive feedback.
- AgentCore `792d2421` was clean. After the review limit in
  `src/run.js` (`runPrompts`), resume manually. In `src/git.js`,
  `progress` uses the latest review result for the prompt path.
