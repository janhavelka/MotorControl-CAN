# Prompt 74. Reference self-repair example

The example uses the existing CAN worker, command ingress, native owner and per-axis inhibit. The portable core has no background retry or scheduler. Firmware users can replace the policy or stage changes on an idle binding. Physical single-node unplug and return require the owner. [CLI reference](../cli_contract.md#reference-repair-policy)

## Evidence and design decisions

The source check found MotorControl-RS clean at `1aebb59741ae71b2376be41d5ac66e9329eafcf5` and FieldCore-node clean on rodtester at `b5ab02a9a0246bd258a9c61031bf96f216e3163e`. The FieldCore code paths below are relative to that repository. [Original FieldCore review](2026-11-17_fieldcore_rs485_audit.md)

| Source and mechanism | Application decision |
| --- | --- |
| MotorControl-RS `examples/common/RtuRunner.cpp`, `Runner::recover` | Adopt the requirement for local transport retirement before reopening. CAN uses TX reports, a controller epoch and CANopen route reuse. The serial direction latch, turnaround and RTU idle interval stay with RS485. |
| FieldCore `src/rs485/Rs485Task.cpp`, `pushTrace` and owner cycle | Adopt bounded ordered transitions, per-node counters and a single owner. CAN continues asynchronous heartbeat, PDO and EMCY dispatch while servicing separate bindings. |
| FieldCore `src/devices/rs485_motor/Rs485MotorModule.cpp`, `applyRuntimeConfig` | Adopt validation that forbids motor retries. The native operation and the particular upload evidence decide the CAN R/W/M/N class. An opt-in quick stop is a distinct urgent attempt. |
| FieldCore `ShzkDeviceModule::retryOrFinish`, sensor polling and timeout | Adapt retry backoff and the fixed outer cutoff to reviewed uploads. An answered error establishes presence. Conditional setting readback and native resync address CANopen's different transaction semantics. |
| FieldCore `HealthCoordinator`, required/optional aggregation | Adopt worst Required status and boot grace for missing evidence. Explicit faults remain visible. Controller loss freezes individual rows. |
| FieldCore `src/measurement/rodtester/RodCycleCoordinator.cpp`, `requestMotorReconciliation`, `requestStop`, `stoppedFresh` and `stopConfirmed` | Adopt post-inhibit standstill acquisition and preserve original results. CAN names the binding, node, fault and inhibit generations at admission and rechecks them before acknowledgement. |
| FieldCore owner restart, alert and failure accounting | Adapt to bus-off, lost RX, expired TX and confirmed failed installation. The same reserved controller lane serves explicit and scheduled recovery. Neither a server abort nor a node miss schedules a restart. |

**Device evidence.** The CL86-C 86C English protocol manual p. 17 and the EDS entry 2100 describe the U16 monitor. EDS 606C gives signed actual velocity. The example uses the existing reviewed standstill operation. The manual's alarm-reset section and p. 18 list a separate vendor alarm-clear object, 2301. The example uses the existing model-specific `prepareClearAlarm` and its checked 6040 sequence. It never writes 2301 directly. Fault/history acquisition is explicit through the selected slot and consumes no repeat permission. It adds no raw command word, manufacturer delay, NMT reset, save or enable sequence. The EDS and manuals do not prove absence of read side effects for every firmware. DEC-1 reads keep their accepted-unqualified effect. Ordered-server reuse under Q18 is an application assumption. [Prompt 55](prompt_55.md) and [timing evidence](prompt_73.md)

## Checking the policy

The fixtures exercise the real owner/SDO path with controlled frames. The presence fixture tests thresholds, error versus miss, local endings, interface loss, heartbeat, EMCY, event suppression, aggregation and staged application. The transfer fixture checks original cutoffs, delayed replies, marker and ticket identity. The recovery fixture exercises cause selection, controller limits, urgent results, incident generations and standstill. The runtime motion fixture uses the common CLI and submits typed work against a policy-disabled lane.

The independent transfer and recovery reviews led to an exact checked setting admission, a fresh read budget after even the last QUICK_STOP repeat, a receipt-time check for interpretation changes, and a check for competing work immediately before standstill acknowledgement. An uncertain setting download keeps its original outcome after readback. A repeated QUICK_STOP has a new native operation identifier.

The Release integration checks covered the headless job, presence, supervised transfers, recovery, runtime motion, ingress and commissioning. An additional test distinguishes a pending SYNC transmission from an idle armed producer or a retained terminal. Strict Doxygen 1.13.2 extraction and the target stack checks passed. The native console returned a complete 374-byte JSONL record for `@4294967295 help repair` against its 511-byte record limit. The export checker caught a repository-relative README link to the CLI guide. The package now links to the repository copy of that guide.

## S2 fixture

Before updating firmware, the two CL86-C drives on the recorded S2 fixture each completed the 22-transfer read-only actions snapshot. The running image reported source `126b416c`, UART at 3,000,000 baud and 100,000 microsecond response timeouts. Both drives reported zero 1001, 603F and 606C. Node 1 reported 2100=0011, 6041=8050 and position -1519. Node 2 reported 2100=0014, 6041=4050 and position 2209. Each record was explicitly released. These are pre-change measurements.

The physical single-node cable pull and return remain deferred under the owner-absence rule. The observer action is to disconnect only one drive while the peer stays attached, confirm Degraded and Offline, observe the permitted probe cadence, reconnect, then capture Online and the peer's uninterrupted evidence. The longer policy soak belongs to prompts 66 and 71. [Deferred work](../prompts/README.md#deferred-to-owner-return)

The first integrated S2 binary measured 1,055,232 bytes, 6,656 bytes beyond the original factory partition. The bench now selects the stock ESP-IDF 1500 KiB single-factory layout on its 4 MiB target. Its NVS, PHY and application offsets match the original layout.

On `b7a28645`, ordinary probes with a response budget of 1–3.5 ms expired in the host queue before transmission. At 4 ms the drive answered. These outcomes correctly produced one attempt each. The S2 bench therefore has a one-use, explicitly armed experiment that records and withholds the first matching node 1 reply after confirmed transmission. The normal owner performs the timeout, marker and repeat. The operator can inspect the withheld frame and its receive-time bounds.

The same run exposed repeated interface-overflow events as the rolling traffic trace replaced its oldest entry. At the sample the owner had recorded 1,140 trace replacements, zero RX overflows and zero queue rejections. Trace and notification-history replacements now update their own counters. Rejected command admission and driver RX overflow still emit the interface event.

On software commit `3510a486`, the S2 confirmed the original node 1 TX, captured the excluded response and completed the marker and a successful distinct repeat inside the original deadline. Node 2 completed a checked QUICK_STOP, refused an inadmissible HALT with zero additional TX, reconciled on fresh standstill and completed a separately requested move from 2200 to 4000. A final checked stop and 44 read-only regression transfers confirmed the final drive reports and preserved settings. The earlier node 1 best-effort stop retains its uncertain outcome. [Fixture records and results](../bench/20261204-p74-repair/README.md)

All 205 registered host checks passed across local runs, including 162 rebuilt compiled tests. The initial local CTest run exposed an exported README link and several fixture timeouts under concurrent Windows builds. Direct fixture runs verified the package consumers, planning validators and CLI. The CI mutation tests also caught missing entries in the simulated CTest inventory and a test that assumed its first record was named `core`. The real inventory and the corrected 22-case mutation suite passed. Pinned Doxygen and the S2/S3 strict stack gate passed. The S2 owner task used 1920 bytes at `-Os` and 2016 bytes at `-Og` in the supplemental SDK frame check. These are compiler-reported single-frame sizes.
