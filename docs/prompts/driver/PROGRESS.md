# CL86-C qualification progress

**27 December 2026** · [Driver index](README.md) · [Scope](../README.md) · [Version 2 archive](../archive/v2/README.md)

Continue on `main` tracking `origin/main`. The driver plan replaces the
21 open assignments at `30b976e4`. Version 2 retains 57 completed, 17
partial and four pending verdicts. Superseding a prompt grants no support.
The [optional index](../optional/README.md) separates firmware policy and
additional platforms.

The [prompt checker](../../../scripts/check_promptset.py) rejects incorrect
allocations, mismatched reports and bench links missing from the package
report. The [operation checker](../../../scripts/check_lichuan_operations.py)
ties 196 read, 15 setting and 23 manual workflow claims to reviewed API
calls and registered tests. All four hardware qualification counts remain zero.

[AgentCore](../START_HERE.md#agentcore-in-vs-code) uses the [manifest](SEQUENCE.json) for
unfinished packages. The completed P7 row below records evidence only.
The [P1 handoff](../START_HERE.md#scheduled-codex-agentloop)
retires the host assignment while the physical evidence remains open.

## Next ready

Use the [software completion queue](../software_completion/PROGRESS.md)
for the new host pass. Begin with [SC01](../software_completion/SC01_claims.md).
Track P6a–P6e and P8a, P8a1, P8b and P8c there as host assignments. The table
below retains the physical and CI requirements of the full packages.

The [residual software audit](../../reports/residual_software_audit.md)
covers the shared S2 runners, stop line, startup, recovery, bench grant
ordering, installed consumer and storage. The read-only two-drive
baseline used the existing image. It changes no qualification count.

[P4](../../reports/P4.md#integrated-verification) passed all ten host exit
tests, full GCC verification and firmware builds for `f736110d`. Remote
CI remains deferred. A released-axis trial needs independent timestamps
for SYNC, RPDO, TPDO and SDO. Establish
remote withdrawal on both drives before any common trigger. The next
independent package is [P6](P6_homing_io.md).

[P3 configuration](../../reports/P3.md#verification-after-backlog-integration)
passed the nine focused tests, full GCC/Ninja verification and the S2
bench and S3 probe compile checks on `1055c591`. Final post-push CI is open.
Physical qualification requires an attended isolated drive with a documented
route back. Keep motion inhibited after restart.

[P2](../../reports/P2.md) passed full GCC/Ninja verification and the S2
bench and S3 probe compile checks on `dbbc5f4c`. Keep the forward record
closed pending attended travel and stop measurements.
[P1](../../reports/P1.md) passed
independent host review and full local GCC verification on `f6f75210`
(206 tests, consumers and Doxygen). Remote CI remains deferred until the
prompt set finishes. Keep S57 displacement and S58 uncertainty open.
Physical work includes the cancelled mode 1 word-seven trial,
mode 3 idle release and independent travel and torque measurements.
Keep the tested host changes separate from physical qualification. [P5](../../reports/P5.md)
covers the two standalone U16 reads under one-use review. The example
supervisor now refuses a reset on a conflicting current emergency report.
Keep Q20 polling closed and the H04 independent capture open.
An unavailable switch fixture or bus recorder affects only the dependent tests.

| ID | Assignment | State | Existing evidence and next result |
| --- | --- | --- | --- |
| P7 | [Coverage](../../reports/P7.md#inventory-at-30b976e4) | COMPLETE | [P7 report](../../reports/P7.md) accounts for 202 entries and 53 manual keys. [Node 1](../../bench/20261103T0118Z-identity1/rx.txt) and [node 2](../../bench/20261103T0118Z-identity2-b/rx.txt) returned one-byte versions and count 5. P1 and P5 subsequently added three standalone reads. See [I04](../../backlog.md#identity-and-read-coverage). |
| P1 | [Enable and stops](P1_enable_stop.md) | Partial | [P1 report](../../reports/P1.md) covers the verified signed `605D` read, stop admission and seven release experiments. Host pass recorded. [Shaft observations](../../bench/20261209-attended/README.md) leave S57 and S58 open. Check word-seven cancellation and mode 3 idle separately. Measure stop travel and holding torque after quick stop and restart. |
| P2 | [Motion](P2_motion.md) | Blocked | [P2 report](../../reports/P2.md) reviews [019 and 025](../../bench/20261208-attended/runs.zip) separately. All 14 exit tests passed. Host tests cover S22 timing, the seven-field stop age limit and ½ turn/s to 30 rpm. [Record](../../records/lichuan_c_velocity_forward.md) closed. Measure word-seven and user-unit travel with current loop and scale reads, independent cutoff and verified stops. |
| P3 | [Configuration](P3_configuration.md) | Blocked | [P3 report](../../reports/P3.md) records the host checks and field comparison. [Node 5 heartbeat](../../bench/20261210-attended/runs.zip) left identity unconfirmed. Check isolated recovery, 125/250 kbit/s and restoration before saved-address trials. Two saves in one session still need a budgeted cold comparison. |
| P5 | [Faults](P5_faults.md) | Blocked | [P5 review](../../reports/P5.md#resumed-review) covers the original 11 tests, the conflicting EMCY regression, I04 and the [reset inventory](../../reports/prompt_50_fault_evidence.json). Recheck both driver settings cases at the next exit. [Recovery](../../bench/20261210-attended/runs.zip) required explicit action. [Local checks passed](../../reports/P5.md#verification-follow-up). Verify a natural fault, shaft and reference effects, post-loss identity and independent CAN ordering. Remote CI deferred. |
| P4 | [PDO and synchronization](P4_sync.md) | Blocked | [P4 report](../../reports/P4.md) covers all 89 keys, identifier changes, delayed samples, pulse inhibition and per-axis stops. [Both Shutdown experiments restored](../../bench/20261217-clocked/README.md#second-restoration). Verify the ID change and timers on isolated hardware, remote buffering and withdrawal, sample timing and moving stop skew. Shared quick stop excluded. |
| P6 | [Homing and I/O](P6_homing_io.md) | Partial | [Input baseline and host tests](../../reports/prompt_77.md). Check both soft-limit orders and establish a first homing procedure. Switch, output and tuning evidence remains open. |
| P8 | [Handoff](P8_handoff.md) | Partial | [Installed host tests](../../reports/residual_software_audit.md#installed-consumer--i02) cover owner handoff, deferred TWAI submission, result retention and peer service. The [minimal mode read](../../../examples/minimal_idf/README.md) builds. Exercise the isolated consumer on both drives and publish the supported subset and exclusions. |

Use the [coverage guide](../../coverage.md), [backlog](../../backlog.md) and
[roadmap](../../roadmap.md) for cross-cutting issues. Update the linked evidence
when a result changes. Use `COMPLETE` only with links to the package report and the bench evidence.
Keep the assignment link first. Without a review commit, AgentCore uses
the first plain `.md` link on a table row if any cell starts with
`COMPLETE` or `CLOSED`. Reserve completion markers for the state column.

## Source checks at the driver handoff

The cleanup review on 26 December checked MotorControl-RS `a9f12947`
and FieldCore-node `41060aa5`. Both working trees were clean.
RS `include/MotorControlRS/Axis.h` defaults `PositionRequest` to relative.
Its `src/Axis.cpp` checks generation and the absolute origin in `preparePosition`.
The CAN quickstart explicitly requests an absolute target.
In FieldCore-node `src/devices/rs485_motor/Rs485MotorModule.cpp`,
`startMotor` still refuses work over an unread result and `takeMotorResult`
copies before release. Keep both ownership rules.

Earlier checks for the package handoff follow.

- MotorControl-RS `fa68a242` was clean. In
  `src/profiles/ess_rs/Velocity.cpp`, `prepareVelocity` requires poll
  coverage of the finite duration. Keep the additional CAN stop budget.
- FieldCore-node `2b716ed2` was clean. In
  `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` protects an
  unread result and `takeMotorResult` copies it before release. Keep both
  rules in the consumer.
- MachineCore `ef49a854` was clean. “Physical joints and logical axes” in
  `docs/motion-and-control.md` is unchanged since `ab9ae01b`. Keep transforms
  and group policy in the consumer. Its settling rules do not qualify drive feedback.
- AgentCore `792d2421` was clean. After the review limit in
  `src/run.js` (`runPrompts`), resume manually. In `src/git.js`,
  `progress` uses the latest review result for the prompt path.
