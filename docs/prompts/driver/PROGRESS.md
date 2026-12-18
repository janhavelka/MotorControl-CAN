# CL86-C qualification progress

**18 December 2026** · [Driver index](README.md) · [Scope](../README.md) · [Version 2 archive](../archive/v2/README.md)

Continue on `main` tracking `origin/main`. The driver plan replaces the
21 open assignments at `30b976e4`. Version 2 retains 57 completed, 17
partial and four pending verdicts. Superseding a prompt grants no support.
The [optional index](../optional/README.md) separates firmware policy and
additional platforms. No new firmware or live bench run was part of this reorganization.

The AgentCore 0.6.0 queue uses the [local manifest](SEQUENCE.json). Select
`docs/prompts/driver` as described in [START_HERE](../START_HERE.md).
The runner tracks reviews in Git. These rows track driver evidence.

The 18 December handoff checked AgentCore 0.6.0 at `9aeebb6` (clean).
`src/sets.js` functions `load` and `marked` use local filenames and uppercase
completion markers. `src/run.js` assigns commits to the runner. The driver
boundary from the [CANopen review](../../audit/2026-12-18_cl86_canopen.md#consumer-boundary-checked-on-18-december)
still applies. MotorControl-RS at `34baa1b` had two unrelated untracked
manifests. Its `examples/common/RtuBusOwner.cpp` was unchanged. Keep
`BusOwner::admitUrgent` admission separate from `BusOwner::collect` results.
FieldCore-node remained clean at `cd9b2a1f` with the same commissioning boundary.

## Next ready

Start with P7. The source checks and ownership inventory are ready.
Reconcile public operations, runnable examples and existing captures first.
Work on real gaps in the order below. An unavailable switch fixture or
bus recorder affects only the dependent tests.

| ID | Assignment | State | Existing evidence and next result |
| --- | --- | --- | --- |
| P7 | [Coverage](P7_coverage.md) | Partial | [Drive audit](../../audit/2026-12-18_cl86_drive.md) and [CANopen audit](../../audit/2026-12-18_cl86_canopen.md). Reconcile all 202 EDS entries and 53 manual items against actual calls and tests. |
| P1 | [Enable and stops](P1_enable_stop.md) | Partial | [Shaft observations](../../bench/20261209-attended/README.md). Decide release cases and measure torque and movement after quick stop and reboot. |
| P2 | [Motion](P2_motion.md) | Partial | [Speed and ramp evidence](../../reports/prompt_60.md). Finish velocity records and user-unit trials with independent travel checks. |
| P3 | [Configuration](P3_configuration.md) | Partial | [Both heartbeats retained](../../reports/prompt_61.md). Resolve requested-address confirmation, saved address and remaining field retention. |
| P5 | [Faults](P5_faults.md) | Partial | [Fault cases](../../reports/prompt_32.md). Reconcile reset routes, fault history, reference effects and uncertain results after loss. |
| P4 | [PDO and synchronization](P4_sync.md) | Partial | [Both Shutdown experiments restored](../../bench/20261217-clocked/README.md#second-restoration). Verify buffering and withdrawal before attempting a common start. |
| P6 | [Homing and I/O](P6_homing_io.md) | Partial | [Input baseline and host tests](../../reports/prompt_77.md). Physical switches, electrical outputs, tuning evidence, homing and drive limits remain. |
| P8 | [Handoff](P8_handoff.md) | Pending | [Minimal consumer](../../../examples/minimal_idf/README.md) builds. Exercise the installed packages on hardware and publish the supported subset and exclusions in the repository. |

Use the [coverage guide](../../coverage.md), [backlog](../../backlog.md) and
[roadmap](../../roadmap.md) for cross-cutting issues. Update the linked evidence
when a result changes. Use `COMPLETE` only with links to the package report and the bench evidence.
AgentCore reads this exact uppercase state when it has no review commit.
