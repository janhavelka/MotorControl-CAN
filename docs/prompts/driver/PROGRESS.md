# CL86-C completion progress

[Instructions](README.md) · [Manifest](SEQUENCE.json) · [Audit](../../reports/residual_software_audit.md) · [Earlier paths](README.md#earlier-paths)

## Next ready

Select **[18 · Audit the integrated software independently](18_review.md)**
through the [AgentCore handoff](../START_HERE.md#agentcore-in-vs-code) on
`main` tracking `origin/main`. Use the [P6 review](../../reports/P6.md#09),
[consumer integration](../../reports/P8.md#12),
[timing comparison](../../reports/residual_software_audit.md#17) and
[campaign review at `66223498`](../../reports/residual_software_audit.md#independent-review-at-66223498).
Keep the review offline. Candidate freeze and attended measurements
remain with steps 19 and 30.

## Host work

Steps 01–06 are complete and retired from the queue. Their titles link to
the original instructions at `ea106f59`. For an offline copy, use
`git show ea106f59:docs/prompts/driver/06_limits.md` with the relevant filename.
The evidence column links to the local reports. Host order continues with 07–17, 27–29,
then the integrated review and candidate in 18–19. Preserve applicable earlier results. Link a completed
step to [its own report section](README.md#record-the-result). A host pass
leaves the package's physical and CI requirements open.

| Step | Assignment | State | Next check or evidence |
| --- | --- | --- | --- |
| 01 | [Reconcile the audit against this revision](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/01_claims.md) | COMPLETE | [Review, counterexamples and owners](../../reports/residual_software_audit.md#01) at `f715fc90`, [rechecked through step 06](../../reports/residual_software_audit.md#independent-recheck-at-ea60b6c3). Host reconciliation only. |
| 02 | [Diagnose startup waits and resets](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/02_startup.md) | COMPLETE | [Host checks](../../reports/residual_software_audit.md#02) at `07adf9a1` and `8e6a0f48`. [Recheck](../../reports/residual_software_audit.md#independent-startup-recheck-at-ea60b6c3) covers commissioning, split resets and capture integrity. Historical causes remain open. |
| 03 | [Recover a route and refresh motion evidence](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md) | COMPLETE | [Recovery, discard and explicit refresh](../../reports/residual_software_audit.md#03) at `032bb312` and `fe9668a6`. [Recheck](../../reports/residual_software_audit.md#independent-recovery-recheck-at-3270f90e) covers mixed replies, snapshot publication and record selection. Replug and pause005 checks remain open. |
| 04 | [Verify wired stop and watchdog behavior](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/04_stop.md) | COMPLETE | [Blocked output, health, clock and pin checks](../../reports/residual_software_audit.md#04) at `744a11f5`. [Recheck](../../reports/residual_software_audit.md#independent-stop-recheck-at-3270f90e) covers delayed service and refused releases. Electrical response and rearm remain unmeasured. |
| 05 | [Check digital input edits and restoration](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/05_inputs.md) | COMPLETE | [Protected edits and single-bit trials](../../reports/P6.md#05) at `b18cfeaf`. [Recheck](../../reports/P6.md#input-restoration-and-delayed-handoff) covers live reservations, cancellation and expiry. O1–O3 and H05 remain open on the bench. |
| 06 | [Check soft limits and retreat admission](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/06_limits.md) | COMPLETE | [Retreat, recovery, selector orders and timing](../../reports/P6.md#06) at `abcc06db`. [Recheck](../../reports/P6.md#bound-window-and-trigger-handoff) covers selector contradictions and loss of the move's window. Travel and enforcement remain unmeasured. |
| 07 | [Establish the first homing observation path](07_homing.md) | COMPLETE | [Host checks and first-observation blockers](../../reports/P6.md#07) for methods 17, 18, 24 and 29. [Review of `9e468b93`](../../reports/P6.md#boot-up-and-stop-evidence-review) fixed boot-up before settlement and contradictory stop evidence. Q11 return and Q14 setup/offset remain open. |
| 08 | [Review output, filter and tuning restrictions](08_outputs.md) | COMPLETE | [Typed reads, loop freshness and refusals](../../reports/P6.md#08) cover P6 work 5 on the host. Separate trials verify expiry before handoff and readback after an on-time handoff. Output mapping, polarity, electrical response, filter timing and motor-specific bounds remain open. |
| 09 | [Review P6 coverage and unresolved evidence](09_review.md) | COMPLETE | [Combined review](../../reports/P6.md#09) reconciled 51 indexes, 73 entries and 22 manual keys. Fixed stale readback after boot, home parameter retirement and stop correlation. [Attended work and P8 exclusions](../../reports/P6.md#attended-checks-and-p8-exclusions) remain. |
| 10 | [Build isolated native and ESP-IDF consumers](10_consumers.md) | COMPLETE | [Step 10 host exit](../../reports/P8.md#10) at `308f4d49` covers nine CTest cases, the standalone C++11 package run and both pinned ESP32-S3 configurations with rejection checks. Remote CI deferred and unverified. |
| 11 | [Guard the installed consumer against missed faults](11_guard.md) | COMPLETE | [Step 11 host exit](../../reports/P8.md#11) verified the standard package run and 60 promptset fixtures at `e314a4a5`. The paired EMCY and misassigned peer tracker regressions passed at handoff and after deferral. All five CTest cases passed. |
| 12 | [Exercise explicit two-axis operation and loss](12_integration.md) | COMPLETE | [Host exit at `9cd24dbd`](../../reports/P8.md#12) verified all 60 standard Ninja package results, including the step 27 installed record and both TWAI axes. All 12 CTest cases passed. The isolated ESP32-S3 image and stack evidence were rechecked. |
| 13 | [Verify workload and trace accounting](13_soak.md) | COMPLETE | [Independent host review](../../reports/residual_software_audit.md#13) passed all nine cases, including 11 frozen dump scenarios, PDO dispatch and rejection, pretrial attribution and grant ordering. Attended map restoration and remote CI remain unverified. |
| 14 | [Preserve soak results until settlement](14_settlement.md) | COMPLETE | [S29 host result and independent review](../../reports/residual_software_audit.md#14) verify trial reuse, ticket and marker settlement, bench admission and matching capture IDs. Ten CTest cases and the rebuilt compile-only S2 image passed. Loaded UART and remote CI remain unverified. |
| 15 | [Measure capacity and retained storage](15_memory.md) | COMPLETE | [Independent review at `ddc65f41`](../../reports/residual_software_audit.md#15) fixed ambiguous image and consumer evidence. Both compile-only builds, both strict database orders, independent size and alignment probes and all eight CTest cases passed. Loaded heap, stack, timing and remote CI remain unverified. |
| 16 | [Check axis placement and retained data](16_storage.md) | COMPLETE | [Independent review at `5dba12b8`](../../reports/residual_software_audit.md#16) fixed paired admission when a placement callback reported success without an axis. Placement, guarded transfer, pending events, stop capacity and retention passed at 2/8 and 3/8. Loaded memory, service timing and remote CI remain unverified. |
| 17 | [Measure service gaps and queue pressure](17_timing.md) | COMPLETE | [Independent review at `710d53a8`](../../reports/residual_software_audit.md#17) verified both capacities, matched position, soak settlement, compact watch replay and local validator timing. Fixed UART attribution, sequence bounds and the supplemental PDO guard fixture. S41 attribution, loaded image and real position timing, 3 Mbaud behavior and remote CI remain unverified. |
| 27 | [Drive host closure](27_drive_host.md) | COMPLETE | [Independent review at `29193dfd`](../../reports/residual_software_audit.md#27) verified the four host exits, stop budgets and specimen accounting. Fixed persistence replay and restore backup checks. Physical cases and remote CI remain unverified. |
| 28 | [Bus and consumer host closure](28_bus_host.md) | COMPLETE | [Review through `d6cf89f6` and nine trial groups](../../reports/residual_software_audit.md#28) cover the PDO request and restore checks, interrupted watches, P6 refusals and relocated consumer. Five compile-only images rechecked. Physical blockers remain and remote CI is deferred and unverified. |
| 29 | [Campaign rehearsal](29_campaign_host.md) | COMPLETE | [Offline rehearsal and replay](../../reports/residual_software_audit.md#29) cover 21 groups, 169 actions and 16 exclusions. [Independent review](../../reports/residual_software_audit.md#independent-review-at-66223498) checked acquisition order, NMT, restoration, incident approval and all 338 interruptions. All 215 contracts, packages and Doxygen passed. Physical evidence and remote CI remain unverified. |
| 18 | [Audit the integrated software independently](18_review.md) | Pending | Reconcile cross-module regressions, evidence and unresolved findings. |
| 19 | [Prepare the scoped firmware handoff](19_candidate.md) | Pending | P8 work 4–5. Verify the supported subset and identify every deferred check. |

## Driver qualification

After all host exits, [30](30_hil.md) is the sole attended assignment.
Use `python scripts/hil.py --plan` to inspect coverage offline. The rows
below are its case verdicts. All seven must satisfy their original exits.
Cases 20–26 retain their package and report IDs. P1 has a
[recorded host pass](../START_HERE.md#scheduled-codex-agentloop) and is
excluded from automatic selection. Its physical work stays open. Use the
[package rules](README.md#running-one-package) and check prerequisites
per procedure. P7 below records the completed inventory only.

| Step | Assignment | State | Next check or evidence |
| --- | --- | --- | --- |
| 20 | [P1 · Enable and stops](20_enable_stop.md) | Partial | [P1 report](../../reports/P1.md) covers the verified signed `605D` read, stop admission and seven release experiments. Host pass recorded. [Shaft observations](../../bench/20261209-attended/README.md) leave S57 and S58 open. Check word-seven cancellation and mode 3 idle separately. Measure stop travel and holding torque after quick stop and restart. |
| 21 | [P2 · Motion](21_motion.md) | Blocked | [P2 report](../../reports/P2.md) reviews [019 and 025](../../bench/20261208-attended/runs.zip) separately. All 14 exit tests passed. Host tests cover S22 timing, the seven-field stop age limit and ½ turn/s to 30 rpm. [Record](../../records/lichuan_c_velocity_forward.md) closed. Measure word-seven and user-unit travel with current loop and scale reads, independent cutoff and verified stops. |
| 22 | [P3 · Configuration](22_configuration.md) | Blocked | [P3 report](../../reports/P3.md) records the host checks and field comparison. [Node 5 heartbeat](../../bench/20261210-attended/runs.zip) left identity unconfirmed. Check isolated recovery, 125/250 kbit/s and restoration before saved-address trials. Two saves in one session still need a budgeted cold comparison. |
| 23 | [P5 · Faults](23_faults.md) | Blocked | [P5 review](../../reports/P5.md#resumed-review) covers the original 11 tests, the conflicting EMCY regression, I04 and the [reset inventory](../../reports/prompt_50_fault_evidence.json). Recheck both driver settings cases at the next exit. [Recovery](../../bench/20261210-attended/runs.zip) required explicit action. [03](../../reports/residual_software_audit.md#03) checked the host path. [Local checks passed](../../reports/P5.md#verification-follow-up). Verify a natural fault, shaft and reference effects, post-loss identity and independent CAN ordering. Remote CI deferred. |
| 24 | [P4 · PDO and synchronization](24_sync.md) | Blocked | [P4 report](../../reports/P4.md) covers all 89 keys, identifier changes, delayed samples, pulse inhibition and per-axis stops. [Both Shutdown experiments restored](../../bench/20261217-clocked/README.md#second-restoration). Verify the ID change and timers on isolated hardware, remote buffering and withdrawal, sample timing and moving stop skew. Shared quick stop excluded. |
| 25 | [P6 · Homing and I/O](25_homing_io.md) | Partial | [Input baseline](../../reports/prompt_77.md), [wired stop software](../../reports/residual_software_audit.md#04) and [05–09 host review](../../reports/P6.md#09). Start with a fresh two-node baseline and the [attended checks](../../reports/P6.md#attended-checks-and-p8-exclusions). O2, first retreat and each home method need independent observations. Switch response, mode-6 enable and return, setup and offset, drive enforcement, output mapping and DOCOM measurements, filter timing and motor-specific tuning remain open. |
| 26 | [P8 · Handoff](26_handoff.md) | Partial | [Step 28](../../reports/residual_software_audit.md#28) revalidated the relocated consumers, installed guard, both fake bindings and the separate ESP32-S3 images. [Step 29](../../reports/residual_software_audit.md#29) rehearsed handover, mode reads and interruption. Candidate checks, attended two-drive operation, loss and restoration, and exact-commit CI remain open. |
| P7 | [Coverage](../../reports/P7.md#inventory-at-30b976e4) | COMPLETE | [P7 report](../../reports/P7.md) accounts for 202 entries and 53 manual keys. [Node 1](../../bench/20261103T0118Z-identity1/rx.txt) and [node 2](../../bench/20261103T0118Z-identity2-b/rx.txt) returned one-byte versions and count 5. P1 and P5 subsequently added three standalone reads. See [I04](../../backlog.md#identity-and-read-coverage). |

Use the [coverage guide](../../coverage.md), [backlog](../../backlog.md) and
[roadmap](../../roadmap.md) for cross-cutting issues. Update the linked evidence
when a result changes. For qualification, use `COMPLETE` only with links
to the package report and the bench evidence.
Keep the assignment link first. Without a review commit, AgentCore uses
the first plain `.md` link on a table row if any cell starts with
`COMPLETE` or `CLOSED`. Reserve completion markers for the state column.

## Earlier package checks

The [residual software audit](../../reports/residual_software_audit.md)
covers the shared S2 runners, stop line, startup, recovery, bench grant
ordering, installed consumer and storage. The read-only two-drive
baseline used the existing image. It changes no qualification count.

[P4](../../reports/P4.md#integrated-verification) passed all ten host exit
tests, full GCC verification and firmware builds for `f736110d`. Remote
CI remains deferred. A released-axis trial needs independent timestamps
for SYNC, RPDO, TPDO and SDO. Establish
remote withdrawal on both drives before any common trigger.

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

The driver plan replaces the 21 open assignments at `30b976e4`.
Version 2 retains 57 completed, 17
partial and four pending verdicts. Superseding a prompt grants no support.
The [optional index](../optional/README.md) separates firmware policy and
additional platforms.

The [prompt checker](../../../scripts/check_promptset.py) rejects incorrect
allocations, mismatched reports and bench links missing from the package
report. The [operation checker](../../../scripts/check_lichuan_operations.py)
ties 196 read, 15 setting and 23 manual workflow claims to reviewed API
calls and registered tests. All four hardware qualification counts remain zero.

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
