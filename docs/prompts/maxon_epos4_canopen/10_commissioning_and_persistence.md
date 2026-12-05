# 10 — Commissioning, communication settings and persistence

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04, 08 and 09. Owns EP-D05, EP-D08 and the persistence side of EP-D14. EP-G09
gates every restart-dependent claim.

## Work

1. Node ID. `2000` (U8, 1..127 and 255; default 255 when the active fieldbus is CANopen; Backup YES) is read at
   boot; if the DIP switches are not all off, they define the node ID, and the active value is visible in `2000`;
   a change takes effect only after a store and a restart (EPFW p124). SW1 switches 1-5 give IDs 1..31; the factory
   setting is switch 1 ON (ID 1) and switch 6 ON (automatic bit rate) (EPHW pp41-43). EP-D05: EPAN p139 lists
   default "[1]". Software cannot read the DIP positions: a `2000` setter requires the caller's declaration that
   all ID switches are off, and the result states that the change is inactive until restart.
2. Bit rate. `2001` (0 = 1 Mbit/s default, 1 = 800k, 2 = 500k, 3 = 250k, 4 = 125k, 5 reserved, 6 = 50k, 7 = 20k,
   8 = 10k not supported, 9 = automatic detection) takes effect after a store and restart; automatic detection is
   active when `2001` = 9 or DIP switch 6 is on (pp124-125); `200A` shows the rate in use (p127). Automatic
   detection needs at least one node with a fixed rate and host frames before the drive's heartbeat starts (EPAN
   p57, p71); if not all nodes produce a boot-up the drive may raise 0x8120 (EPAN p58). Values 5 and 8 reject.
3. Communication change (`prepareCommunication`, `prepareCommunicationConfirmation`, `nextCommunication`,
   `advanceCommunication`): an explicit old and new tuple, an endpoint reservation, the `2000`/`2001` write, a
   save, an explicit restart and a non-changing check at the new tuple. `1010` stores **all** parameters (EPFW
   p71), so the save also persists every other RAM change: require the caller to acknowledge that before the
   save. A lost acknowledgement keeps activation unknown; never replay the write or scan guessed settings.
4. LSS (firmware 0x0160 and later) is accessible only in NMT Stopped (EPCOM p35): switch state global and
   selective, configure node ID 1..127, configure and activate bit timing (table selector 0), store configuration
   (node ID, CAN and RS232 bit rates, EPCOM p38), inquire identity, identify remote and non-configured slaves
   (EPCOM pp35-40); no Fastscan is listed. LSS uses 0x7E5/0x7E4 and is a CiA 305 service for every CANopen family,
   while the owner admits only SDO, NMT and SYNC work (canopen_shared 01). Implement it only after a lead decision
   recorded in the [canopen_shared README](../canopen_shared/README.md); otherwise LSS stays unsupported with that
   reason. Only one node may be in configuration state when a node ID is assigned.
5. Save (`prepareSave`, `nextPersistence`, `advancePersistence`): `1010:01` = 0x65766173 ("save") stores all
   parameters; reading `1010:01` returns 1, "store on command only" (p71; EPAN p149). No document gives a save
   duration or flash endurance: never save automatically or repeatedly for coverage. The SDO confirmation gives
   `ACKNOWLEDGED` only; `verifyPersistence` after an actual restart and readback is separate evidence (EP-G09).
   0x6380 "persistent parameter corrupt" loads defaults (p272).
6. Persistence scope from the ledger's Backup flag (EPFW p64). Backup YES includes `1016`, `1017`, `1029`, all
   PDO records, `2000`, `2001`, `3000`-`3003`, `6007`, `605A`-`605E`, `6060`, `6065`, `6067`, `607C`, `607D`,
   `607F`-`6086`, `6098`-`609A`, `60A8`-`60AA`, `60C2`, `60C5`; Backup NO includes `6040`, `6071`, `607A`,
   `60FF`, `60B0`-`60B2`, `60B8`, `6066`, `2201`, `3201:04` (EPFW pp68-260). A saved `6060` returns as the mode
   at boot (p220). EP-D14: `2201` and `3201:04` are Backup NO although EPRN p4 presents them as configurable.
7. Factory restore (`prepareFactoryRestore`): `1011:01` = 0x64616F6C ("load") restores defaults, allowed only in
   NMT Pre-operational and device state Power Disable, effective after a reset or power cycle (p72); `210C`
   custom memory is cleared (p131). EP-D08: highest subindex 4 but only subindex 1 is described, the text says the
   restore "stores" parameters, and the conditions read both "Pre-Operational and Power Disable" and "all axes
   Power Disable"; only subindex 1 is supported. Inferred from the documented defaults and stated as inferred:
   after restore and restart, a node whose ID comes from `2000` becomes 255 (unconfigured, LSS only) and `2001`
   becomes 1 Mbit/s unless DIP switch 6 selects automatic detection, so a restore can take the drive off the
   bus. Require the caller to acknowledge this and declare how the node will be reached afterwards.
8. Restart is an explicit operation: NMT Reset Node (equal to a power cycle; unsaved parameters lost, EPCOM p32)
   or an application power cycle. It invalidates every binding generation, PDO map, heartbeat, mode and reference
   evidence. Restoration records exclude motion triggers: a restore or restart never re-enables, re-homes or
   resends a set value.

## Deliver

`Persistence.h/.cpp` with `PersistenceContext`, the EPOS4 rows of `Communication.h/.cpp`;
`test/maxon_epos4_persistence_test.cpp` and `test/maxon_epos4_communication_test.cpp`; owner-backed console
routes `epos4 save`, `epos4 restore`, `epos4 communication` with parity tests; commissioning guide section for
EPOS4; coverage; report `maxon_epos4_10.md`.

## Acceptance

Tests cover old and new tuple routing, conflicting owners, a wrong generation, the all-parameters acknowledgement,
the DIP declaration for `2000`, rejected `2001` values, restore refused outside Pre-operational or Power Disable,
the off-bus acknowledgement for restore, write timeout and late confirmation, exceptions, cancellation, stale
readback, and no automatic retry, save or restart. Durable-state simulation only represents the documented
sequence and does not replace restart evidence. Run focused tests, quick verification and exact-commit CI.
Restart-dependent hardware checks need EP-G09's restart control on an identified EPOS4; NOT RUN otherwise.
