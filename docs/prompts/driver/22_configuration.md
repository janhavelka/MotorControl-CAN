# 22 P3 Node address, bitrate and persistence

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the remaining [v2](../archive/v2/README.md) checks from 48, 57, 61
and 70, reusing 38 and 39. Establish what can be configured,
how to find the drive again and which fields survive
power loss. P4 owns PDO behavior. MCU settings storage is application work.

Case specification for [30](30_hil.md). Follow the
[session rules](README.md#running-one-package) and [progress](PROGRESS.md).
[Host 27](27_drive_host.md) owns all software, examples, source
checks and offline tests below, including the host checks in Exit.
[29](29_campaign_host.md) delivers the rehearsed procedures. Reuse
verified results for unchanged paths. Run only the admitted observations
under the [bench rules](../COMMON.md#current-bench-rules) during 30.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 9–10, 15 and 18,
  and EDS `1017`, `1200`, `2203`, `2300` and DeviceInfo. Save is `2300=2`
  and factory restore is `2300=1`, both U16. Neither source defines the
  complete saved set or a flash completion delay. The DIP table omits the
  EDS 50 kbit/s rate. See [Q15 and Q16](../../device_conflicts.md).
- After the first save (115) and restart (214), [node 1](../../bench/20261210-attended/README.md)
  read `6083=200` in 217. The [raw record](../../bench/20261210-attended/runs.zip)
  shows `2201=4000` in 234, operation 51, before operation 53 restored 1000.
  The second session changed `1017` from 0 to 1000 ms and saved (244–247). After
  restart it read `6083=100`, `2201=1000` and `1017=1000` (294–307).
  Factory restore (489) stopped heartbeat. The 20-field
  backup matched after restart despite changes to `1017/2100/6041/6061`.
  Recovery ran in 517–530. Do not repeat this reset for coverage.
- With SW1–5 OFF, the [`2203=5` request](../../bench/20261210-attended/runs.zip)
  timed out with execution uncertain (373). Watches 381 and 383 saw
  heartbeat `705 7F`. The console refused `useaddr 5` locally (382).
  No recorded SDO reply identified the drive at 5. A boot-up could have
  been missed. After the power cycle node 1 returned `2203=0` (393).
  With DIP node 1, a stored 5 coexisted with replies at 1 (356 and 478).
  Run 479 restored the stored value to 0.
  Runs 443–459 checked both drives at 500 kbit/s and again at 1 Mbit/s.
- [16 December](../../bench/20261216-targets/README.md) runs 848 and 850
  read `2300` as 2 and 0. Node 2 received one save (870) and retained
  `1017=1000` before reapplication (934). Its target stayed at 1000 while
  actual position reset to zero. [17 December](../../bench/20261217-clocked/README.md#second-restoration)
  run 1114 matched all 190 communication entries after cold restoration.

## Work

Host 27 covers items 1, 3, 5 and 6. Prepare all mixed items offline.
Take only the observations in items 2–4 and 6.
Use campaign groups `P3-route`, `P3-retention`, `P3-heartbeat`.

1. Use the corrected [report 61](../../reports/prompt_61.md#december-results)
   and [campaign open items](../../bench/20261210-attended/README.md#open-items).
   Update [Q16](../../device_conflicts.md) and [D09](../../backlog.md)
   when new evidence arrives. Preserve the raw records. Close S28 in
   `ProbeCommissioning` using the typed `node-setting confirm requested` path.
   Retire old traffic and the binding before switching to a caller-selected
   session. Retain the terminal write context, uncertainty and used slots
   across the switch. Allow at most two read-only `2203` confirmations
   total on the exact original or requested route, each with its own
   deadline. Refuse `REQUESTED` for a restored zero. Check identity
   separately on an isolated peer. Test confirmation after the write
   deadline, neither candidate answering, a wrong peer, conflicts and late
   replies. Never scan, replay the write or infer activation from a stored value.
2. Verify S28 on an isolated released drive with a recorded DIP photo,
   spare address and demonstrated route back. Retain both CAN identifiers,
   the response or timeout and first valid identity. Restore and verify the
   original route. Bitrate changes use a host reopen and the physical DIP.
   Check the unmeasured 125 and 250 kbit/s switch positions with a matching
   host rate and identity readback. Restore the original rate on both ends.
   Verify that the unsupported 50 kbit/s selection fails before transmission.
3. Build the [commissioning](../../commissioning.md) field comparison from
   existing backups, including unsupported fields, mode and state. Separate
   volatile readback, cold reads with and without a save, factory restore
   and final restoration. Include P4's maps and timers and P1/P2's release,
   targets and reference validity. Keep standalone `2300` upload restrictions
   separate from save and restore. For a
   missing field with a documented reversible change, use the typed API,
   a reviewed save budget and explicit power cycle. Read before reapplying.
   Never infer retention from an unchanged field or the save reply. Leave
   untested fields unknown. Avoid extra saves solely for coverage.
4. Test saved address only after the isolated route check and recovery
   succeed. Verify cold activation and restoration separately. To check a
   second save in one session, use two distinguishable reversible values
   within the approved write budget and compare the final cold readback.
   Do not repeat a save after a lost reply. Link P1 for torque measurements.
5. In host tests inject abort, lost reply and boot-up during save. Preserve
   uncertainty without retry or a clearing write to `2300`. Exercise the
   optional save cap and backup guard set and clear in native tests.
   The caller tracks any budget per drive across address changes. An MCU
   restart clears the RAM counts. The campaign ledger retains attempts
   by address (S27).
6. Resolve [S56](../../backlog.md) for `1017` (U16 RW). [CiA 301 §7.5.2.20](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=109)
   defines periods in milliseconds and zero disables production.
   [`prepareCommunication`](../../../src/profiles/lichuan_c/HeartbeatCommunication.cpp)
   accepts only a change from a fresh zero reading to 1000 ms when its
   other prerequisites hold. Both specimens retained 1000 ms after save
   and restart. Never rely on restart to restore zero.
   Test refusal before download for unverified periods, repeat and disable
   requests. Require a reviewed return path before extending support and
   verify readback, observed cadence or cessation, and restoration.

## Exit

Before freeze, run `node_setting`, `communication`, `heartbeat_communication`, `discovery`,
`persistence`, `configuration_restore`, `probe_commissioning_app`,
`probe_console` and `raw_evidence`.
Reconcile the [P7](../../reports/P7.md#inventory-at-30b976e4) assignments in the P3 report. Separate
stored address, identified active route and cold activation. Record the
supported heartbeat transitions. List each field as retained, lost, unchanged
without proof, refused or unknown. Record failed recovery explicitly. Verify
the final address, bitrate, heartbeat, mode, release, standstill and faults.
Invalidate the old reference after restart and leave motion inhibited.
