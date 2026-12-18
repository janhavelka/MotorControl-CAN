# P4 PDO, synchronization and two drives

[Driver index](README.md) · [Common rules](../COMMON.md) · [Version 2](../archive/v2/README.md) 18, 51, 54 and 61

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

Use the [CANopen review](../../audit/2026-12-18_cl86_canopen.md),
[PDO evidence](../../reports/prompt_18.md), [SYNC procedure](../../sync.md)
and [device conflicts](../../device_conflicts.md) Q17, Q27 and Q28.
Read the original EDS 1005, 1400–1403, 1600–1603, 1800–1803 and 1A00–1A03
and both 86C manuals pp. 11–12. Check the actual map on the selected units.

- [Two-node 10 ms feedback](../../reports/prompt_56.md#sync-10-ms-30-minutes)
  passed for 30 minutes. Receiving one TPDO per pulse does not establish
  when either axis sampled its state.
- [Type-1 RPDO2](../../bench/20261216-targets/README.md#target-only-result)
  exposed the latest target before SYNC. In [both RPDO4 tests](../../bench/20261217-clocked/README.md)
  node 1 acted on 0006 without another pulse. Both maps were restored.
  S2 timestamps cannot tell which side of the nominal boundary it acted on.
- [Independent starts](../../bench/20261217-pair/README.md) were 220–240 ms
  apart in one console trial. Use this only as a comparison.

## Work

1. Inventory available mappings, COB-IDs, type, inhibit and event timer
   readbacks. Reuse tested TPDO1 and asynchronous RPDO4 cases. Identify
   unsupported combinations and test rejection. Measure receiver timer
   behavior separately. Keep stale frames unqualified on reused routes.
2. For the remaining timing question use an independent timestamped capture
   of SYNC, RPDO, TPDO and SDO, including 080, 501 and 181 on node 1.
   First test a released axis with no start edge. Compare wire events with
   the intended cycle. A late TPDO leaves internal timing unresolved.
   Do not repeat the same S2-only trial.
3. Establish whether data is held, replaced and discarded on each specimen.
   Require a verified way to withdraw pending commands remotely before
   queuing a start. Local disarm, timer expiry and a successful download
   alone prove none of these. If this cannot be demonstrated, refuse the
   synchronized start through the public path and report the limitation.
4. Only with those facts and the P1/P2 prerequisites, check a bounded
   common trigger. Confirm both RPDO transmissions before the shared pulse.
   Measure both shaft starts independently, record skew and resolution,
   and distinguish physical starts from feedback timing. Test cyclic target
   changes only for proved set-point semantics. No trajectory planner.
5. Reuse concurrent motion and stop results. Close remaining group-stop
   cases with an occupied channel, a refused or lost result, and a fault
   on one axis where available. Record each axis separately and measure
   wire skew. Keep lost acknowledgements uncertain. P6 owns wired inputs.
6. Disarm SYNC, check standstill and release, restore the original maps,
   re-read the baseline and record any unresolved buffered work. No
   implicit save or replay. Restore after an interrupted trial before reuse.

## Exit

Run `pdo_configuration`, `sync`, `sync_owner`, `probe_sync_console`,
`paired_motion` and `group_stop`. Provide example commands, capture references
and explicit results per map, timer, feedback, start and stop capability. Keep unsupported features
closed. Record exact missing observations for unresolved claims. A common
start requires evidence from both drives. Consumer streaming, retries and
machine sequence policy are outside this package.
