# P3 Node address, bitrate and persistence

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the remaining [v2](../archive/v2/README.md) checks from 48, 57, 61
and 70, reusing 38 and 39. Establish what can be configured,
how to find the drive again and which fields survive
power loss. P4 owns PDO behavior. MCU settings storage is application work.

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 9–10, 15 and 18,
  and EDS `1017`, `1200`, `2203`, `2300` and DeviceInfo. Save is `2300=2`
  and factory restore is `2300=1`, both U16. Neither source defines the
  complete saved set or a flash completion delay. The DIP table omits the
  EDS 50 kbit/s rate. See [Q15 and Q16](../../device_conflicts.md).
- [Node 1](../../bench/20261210-attended/README.md) retained the tested
  ramps, scale and heartbeat across two separate save sessions (115,
  214–247, 294–307). Factory restore (489) stopped heartbeat. The 20-field
  backup matched after restart despite changes to `1017/2100/6041/6061`.
  Recovery ran in 517–530. Do not repeat this reset for coverage.
- In the same campaign, 353–398 showed that with address switches all off,
  `2203=5` changed the active address without a reply or observed boot-up.
  The unsaved change disappeared at restart. Runs 443–459 checked both
  drives at 500 kbit/s and again at 1 Mbit/s via the switches.
- [16 December](../../bench/20261216-targets/README.md) runs 848 and 850
  read `2300` as 2 and 0. Node 2 received one save (870) and retained
  `1017=1000` before reapplication (934). Its target stayed at 1000 while
  actual position reset to zero. [17 December](../../bench/20261217-clocked/README.md#second-restoration)
  run 1114 matched all 190 communication entries after cold restoration.

## Work

1. Close S28 from the [61 report](../../reports/prompt_61.md) using the
   typed `node-setting confirm requested` path. After retiring the old
   operation, support an explicit host route switch. Keep at most two
   confirmation reads. Check identity and original versus requested
   address separately. Reject conflicts, stale replies and unrelated nodes.
   Never scan, replay a lost write or treat a stored number as activation.
2. Verify S28 on an isolated released drive with a recorded DIP photo,
   spare address and demonstrated route back. Retain both CAN identifiers,
   the response or timeout and first valid identity. Restore and verify the
   original route. Bitrate changes use a host reopen and the physical DIP.
   Check the unmeasured 125 and 250 kbit/s switch positions with a matching
   host rate and identity readback. Restore the original rate on both ends.
   Verify that the unsupported 50 kbit/s selection fails before transmission.
3. Build the [commissioning](../../commissioning.md) field comparison from
   existing backups, including unsupported fields, mode and state. For a
   missing field with a documented reversible change, use the typed API,
   a reviewed save budget and explicit power cycle. Read before reapplying.
   Never infer retention from an unchanged field or the save reply.
4. Test saved address only after the isolated route check and recovery
   succeed. Verify cold activation and restoration separately. To check a
   second save in one session, use two distinguishable reversible values
   within the approved write budget and compare the final cold readback.
   Do not repeat a save after a lost reply. Link P1 for torque measurements.
5. In host tests inject abort, lost reply and boot-up during save. Preserve uncertainty
   without retry or a clearing write to `2300`. Exercise the optional save
   cap and backup guard set and clear in native tests.

## Exit

Run `node_setting`, `communication`, `persistence`, `configuration_restore`
and `probe_commissioning_app`. List each result as retained, lost, unchanged
without proof, refused or unknown. Record failed recovery explicitly. Verify
the final address, bitrate, heartbeat, mode, release, standstill and faults.
Invalidate the old reference after restart and leave motion inhibited.
