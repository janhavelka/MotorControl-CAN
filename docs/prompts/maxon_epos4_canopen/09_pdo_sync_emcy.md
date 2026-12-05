# 09 — PDO, SYNC, EMCY and host-loss settings

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04 and the artifacts of prompts [17](../17_pdo_observations.md),
[18](../18_pdo_configuration.md) and [51](../51_sync_producer.md); this family supplies EPOS4 policy to those
services and forks none of them. Owns EP-D01, EP-D02, EP-D03, EP-D17 and EP-D18. EP-G02 and EP-G05 gate
qualification.

## Work

1. PDO resources: four RxPDOs (`1400`-`1403`, `1600`-`1603`) and four TxPDOs (`1800`-`1803`, `1A00`-`1A03`)
   (EPFW pp82-107), each with up to 12 mapping entries and at most 8 bytes on CANopen (p86). EP-D01: EPCOM p34
   says three TxPDOs in the default connection set; use four from EPFW and EPAN p67 and confirm with EP-G02.
   Supply these counts to `PdoProfile`; Lichuan's four sets and N5's eight stay separate facts.
2. Communication records: RxPDO subindices 1-2 only (COB-ID; type 1 synchronous, applied after the next SYNC, or
   255 asynchronous, applied immediately; pp82-85; EPAN p69). TxPDO subindices 1-3 only (COB-ID; type 1, 253 RTR
   only or 255 on change; inhibit time in 100 us, default 10 = 1 ms; pp94-100). **There is no event timer**: no
   periodic asynchronous TPDO exists, and the Lichuan `1800:05` event-timer route refuses an EPOS4 binding before
   TX. Only SYNC rate 1 is supported (EPAN p66); every TxPDO type other than 1, 253 and 255 is outside the range
   (p95). EP-D17: the CODESYS example labels its PDOs "Type 1-240" (EPAN pp81-82); the profile writes 1 only.
3. COB-ID entries: bit 31 = 0 valid, bit 29 must be 0 (11-bit only), identifier 0x181..0x57F (pp82, 94). For a
   TxPDO bit 30 = 1 means no RTR allowed; EP-D18: for an RxPDO bit 30 is described as "RTR allowed / not
   allowed", which CiA 301 does not use; keep the read value and never change it. 0x8150 is raised when a data
   frame (not an RTR) arrives on the drive's own TxPDO COB-ID, for example from another node configured with the
   same identifier (p277), with the Abort connection reaction: stage 11's identifier plan must exclude every other
   producer on those identifiers.
4. Mapping changes, through prompt 18's service: only in NMT Pre-operational (pp86, 100); write 0 to subindex 0,
   write the entries, write the count (p86); EPAN p70 says the change is active immediately. Change a COB-ID only
   while the PDO is invalid (bit 31 set, principles section 2); whether EPOS4 also rejects mapping writes while a
   COB-ID is valid is unknown until EP-G02 or a measurement. A failure after subindex 0 = 0 leaves the PDO disabled:
   report the partial effect, never an invented rollback. PDO configuration persists only after a `1010` save
   (EPAN p70; Backup YES); this stage never saves.
5. Defaults (pp82-107): RxPDO1 0x200+ID {`6040`}, RxPDO2 0x300+ID {`6040`, `6060`}, RxPDO3 0x400+ID {`6040`,
   `607A`}, RxPDO4 0x500+ID {`6040`, `60FF`}, all valid and asynchronous; TxPDO1 0x40000180+ID {`6041`} valid and
   on change; TxPDO2-4 0xC0000280/380/480+ID invalid. After Start Remote Node a default drive takes a controlword
   write from any frame on four RxPDO identifiers, and a too-short frame raises 0x8210 with the Abort connection
   reaction (p279). Host policy: no Start Remote Node for an EPOS4 binding before its RxPDO records have been read
   and the identifier plan admits them. A host RPDO is an unconfirmed motion command: `UNKNOWN` execution, no
   replay. TPDO observations decode only from read-back maps; a host generation is not a wire tag.
6. NMT for an EPOS4 binding: Start 0x01, Stop 0x02, Enter Pre-operational 0x80, Reset Node 0x81, Reset
   Communication 0x82 (EPAN p147; EPCOM pp31-33) through `makeNmtRequest`, each an explicit request to the bound
   node. Pre-operational allows SDO, EMCY and NMT without PDO; Operational adds PDO; Stopped keeps NMT, LSS and
   heartbeat. Reset Node equals a power cycle and loses unsaved parameters (EPCOM p32). No document says an NMT
   state change stops motion; NMT is never offered as a stop. Statusword bit 9 shows Operational.
7. SYNC: the drive only consumes SYNC. `1005` is RW but its range is fixed to 0x00000080, so it cannot produce
   SYNC or move its identifier (p70). `1006`, `1007` and `1019` are absent (pp64-67); EP-D03: EPCOM p30 still
   describes a communication cycle period and synchronous window. The drive learns the period only through `60C2`
   (09b). The host produces SYNC through prompt 51 with DLC 0, because no counter is documented; whether a DLC 1
   SYNC is accepted is EP-G06. No minimum SYNC period, jitter tolerance or SYNC-to-TPDO latency is documented.
   Firmware 0x0170 fixed a "CAN Rx queue overflow" with overlapping PDO and SYNC frames (EPRN p4).
8. EMCY: `1014` is 0x80+ID and read only (p72); one frame per error event with bytes 0-1 code, byte 2 `1001` and
   bytes 3-7 always 0 (p265); no `1015` inhibit time; `1003` holds five entries (p69); `603F` the last error
   (p214). An EMCY is a notification; the CiA 402 fault is statusword bit 3.
9. Heartbeat and host-loss settings, as typed settings with readback, never implicit:
   - `1017` producer (U16 ms, default 0, Backup YES) starts immediately when set (p74; EPAN p71); an enabled
     producer on an inactive bus can raise 0x81FF (p278).
   - `1016` consumer, two entries (bits 23-16 node, 15-0 ms; default 0; Backup YES); monitoring starts after the
     first received heartbeat; maxon recommends at least 20 ms above the producer time (p73; EPAN p72). Reject an
     entry naming this drive's own node ID (p73).
   - `1029:01` (firmware 0x0170 and later): 0 changes to Pre-operational if Operational (default), 1 no change;
     there is no Stopped option (p76).
   - `6007`: 2 Disable voltage, 3 quick-stop ramp then disable (default); there is no "no reaction" value (p213).
     Disable voltage from Operation enabled follows `605B` (p15): with the default `605B` = 0 the axis coasts.
   - 0x8130 takes the `6007` reaction and the `1029` NMT change; recovery is stage 04 item 8 (p277). Node guarding
     (`100C`/`100D`) is absent (pp64-67) though EPCOM pp26, 33-34 mention it (EP-D02): unsupported; no RTR
     guarding frame is sent.
   Reading these settings is not evidence of the drive's reaction to host loss (EP-G05).
10. Bus-level faults 0x8110/0x8111 overrun, 0x8120 passive, 0x8150 collision, 0x81FD bus off, 0x81FE/0x81FF queue
    overflow and 0x8210 PDO length all take the Abort connection reaction (pp266, 276-279): a noisy bus or an
    over-fast TPDO configuration stops or disables the axis. "Event-triggered PDOs can generate immense loads"
    (p95): a TxPDO type 255 with inhibit time 0 needs an explicit caller policy and a bus-load estimate.
11. Console: `nmt`, `heartbeat`, `pdo`, `network` and `sync` reach an EPOS4 binding only for the admitted
    operations above, with unchanged grammar and meaning; others refuse with the EPOS4 reason.

## Deliver

Generated `Pdo.h` policy consumed by `PdoConfiguration.h/.cpp` and `Communication.h/.cpp` for the EPOS4 rows;
`test/maxon_epos4_pdo_test.cpp`, `test/maxon_epos4_network_test.cpp`; owner-backed console parity; coverage, CLI
map, `docs/sync.md` and owner guide notes for EPOS4; report `maxon_epos4_09.md`.

## Acceptance

Tests cover record subindex limits, the absent event timer refused before TX, every invalid transmission type,
bit 29 and range checks, RxPDO bit 30 preserved, mapping refused outside Pre-operational, the three-step mapping
with a failure at each step and its partial effect, default-map exposure after Start refused without the read and
plan, NMT not offered as a stop, SYNC with DLC 0 only, EMCY with non-zero bytes 3-7 retained, the `1016` own-node
rejection, `1029` gated before 0x0170, `6007` and `1029` closed sets, and no automatic save, start or reset.
Run focused tests, quick verification, firmware builds where application code changes, and exact-commit CI.
Hardware NOT RUN; EP-G02 and EP-G05 stay open.
