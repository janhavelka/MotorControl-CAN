# 09 — PDO, SYNC, EMCY and host-loss settings

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04, the artifacts of prompts [17](../../archive/v2/17_pdo_observations.md),
[18](../../archive/v2/18_pdo_configuration.md), [51](../../archive/v2/51_sync_producer.md) and [61](../../archive/v2/61_drive_configuration.md), stage 11's
CANopen identifier check before any Start or COB-ID change (item 5), seam S13 for SYNC and NMT (items 6-7) and
seam S11 for a host `1016` entry (item 9). For each seam, recheck the
[canopen_shared README](../canopen_shared/README.md) seam table and the Git log: extend a claimed or landed seam,
or wait; otherwise record the claim (lead, stage, date) there before the first shared edit. This family supplies
EPOS4 policy to those services and forks none of them. Owns EP-D01, EP-D02, EP-D03, EP-D17 and EP-D18. EP-G02
and EP-G05 gate qualification.

## Work

1. PDO resources: four RxPDOs (`1400`-`1403`, `1600`-`1603`) and four TxPDOs (`1800`-`1803`, `1A00`-`1A03`)
   (EPFW pp82-107), each with up to 12 mapping entries and at most 8 bytes on CANopen (p86). EP-D01: EPCOM p34
   says three TxPDOs in the default connection set, while its own Table 3-13 lists four (`1800`-`1803`); use four
   from EPFW and EPAN p67 and confirm with EP-G02. Supply these counts to `PdoProfile`; Lichuan's four sets and
   N5's eight stay separate facts.
2. Communication records: RxPDO subindices 1-2 only (COB-ID; type 1 synchronous, applied after the next SYNC, or
   255 asynchronous, applied immediately; pp82-85; EPAN p69). TxPDO subindices 1-3 only (COB-ID; type 1, 253 RTR
   only or 255 on change; inhibit time in 100 us, default 10 = 1 ms; pp94-100). **There is no event timer**: no
   periodic asynchronous TPDO exists, and the Lichuan `1800:05` event-timer route refuses an EPOS4 binding before
   TX. Only SYNC rate 1 is supported (EPAN p66); every TxPDO type other than 1, 253 and 255 is outside the range
   (p95). Type 253 is decoded in read-back records only; configuring it is refused until an owner RTR service
   exists (canopen_shared README S12 stays scoped to node guarding). Every default TxPDO COB-ID has bit 30 = 1, no
   RTR allowed (pp94-99). EP-D17: the CODESYS example labels its PDOs "Type 1-240" (EPAN pp81-82); the profile
   writes 1 only.
3. COB-ID entries: bit 31 = 0 valid, bit 29 must be 0 (11-bit only), identifier 0x181..0x57F, or 0x000 only when
   bit 31 = 1 (pp82, 94). For a TxPDO bit 30 = 1 means no RTR allowed; EP-D18: for an RxPDO bit 30 is described
   as "RTR allowed / not allowed", which CiA 301 does not use; keep the read value and never change it. 0x8150 is
   raised when a data frame (not an RTR) arrives on the drive's own TxPDO COB-ID, for example from another node
   configured with the same identifier (p277), with the Abort connection reaction: stage 11's CANopen identifier
   check must exclude every other producer on those identifiers.
4. PDO configuration, communication records (`14xx:01-02`, `18xx:01-03`) as well as mapping, through prompt 18's
   service: only in NMT Pre-operational (EPAN p67, "For PDO Configuration, the device must be in state
   «Pre-Operational»"; EPFW pp86, 100). For mapping write 0 to subindex 0, write the entries, write the count
   (p86); EPAN p70 says the change is active immediately. Change a COB-ID only while the PDO is invalid (bit 31
   set, principles section 2); whether EPOS4 also rejects mapping writes while a COB-ID is valid is unknown until
   EP-G02 or a measurement. A failure after subindex 0 = 0 leaves the PDO disabled: report the partial effect,
   never an invented rollback. PDO configuration persists only after a `1010` save (EPAN p70; Backup YES). This
   stage never saves; a later save of any setting also persists a remap, under stage 10's PDO-persistence guard.
5. Defaults (pp82-107): RxPDO1 0x200+ID {`6040`}, RxPDO2 0x300+ID {`6040`, `6060`}, RxPDO3 0x400+ID {`6040`,
   `607A`}, RxPDO4 0x500+ID {`6040`, `60FF`}, all valid and asynchronous; TxPDO1 0x40000180+ID {`6041`} valid and
   on change; TxPDO2-4 0xC0000280/380/480+ID invalid. After Start Remote Node a default drive takes a controlword
   write from any frame on four RxPDO identifiers, and a too-short frame raises 0x8210 with the Abort connection
   reaction (p279). Host policy: no Start Remote Node and no COB-ID change for an EPOS4 binding before its RxPDO
   records have been read and stage 11's CANopen identifier check, landed in its own commit, admits them. A host
   RPDO is an unconfirmed motion command: `UNKNOWN` execution, no replay. Host RPDOs consume seam S14; prompt 61's
   one-shot `CanBusOwner::admitRpdo` is not S14, and no family raw transmitter substitutes. TPDO observations
   decode only from read-back maps; a host generation is not a wire tag.
6. NMT for an EPOS4 binding: Start 0x01, Stop 0x02, Enter Pre-operational 0x80, Reset Node 0x81, Reset
   Communication 0x82 (EPAN p147; EPCOM pp31-33) through `makeNmtRequest`, each an explicit request to the bound
   node. No document says an NMT state change stops motion; NMT is never offered as a stop and is never
   stop-exempt (prompt 57). Statusword bit 9 shows Operational. These rows supply EPOS4's per-command NMT effects
   to S13 and replace 02b item 5's S13 default deny for EPOS4 only when this stage lands them:

   | Command | Effect to record | Admission beyond the common rule |
   | --- | --- | --- |
   | Start 0x01 | Operational: PDO active, the default RxPDOs accept controlwords (item 5) | Item 5's RxPDO read and the identifier check |
   | Stop 0x02 | Stopped: NMT, LSS and heartbeat only; no SDO or PDO path remains (EPCOM p31) | Fresh `6041` without torque |
   | Enter Pre-operational 0x80 | SDO, EMCY and NMT without PDO | No cyclic lease or PDO-fed operation on the binding |
   | Reset Node 0x81 | Equals a power cycle; unsaved parameters are lost (EPCOM p32) | Fresh `6041` without torque; pending until boot-up |
   | Reset Communication 0x82 | SDO and PDO COB-IDs recalculated and PDO mapping set up (EPCOM p32) | Fresh `6041` without torque; pending until boot-up |
   | Bootstrap Enter Pre-operational | As Enter Pre-operational, sent to a node whose fresh heartbeat reports Stopped (prompt 57) | Admitted under every identity outcome except CONTRADICTED, with its reason recorded |

   Every row needs an admitting identity outcome (the bootstrap row states its own) and no operation of this
   library admitted, in flight or unresolved on the binding, a `1010` save included. "Without torque" is the
   contract's NMT and restart guard (on by default, settable; a result names it when off). Each command revokes
   S13 approvals before TX and is rechecked at hand-off: a binding change, an in-flight save or stale evidence
   retires it, and a command already handed off is reported possibly sent. A reset stays pending until boot-up
   (0x700+ID, data 0x00). A node-0 command that includes an EPOS4 node passes the same rows for that node under
   S13.
   - The 0x8120 (CAN passive) and 0x8130 (heartbeat error) recovery composite of stage 04 is admitted here: an
     explicit user operation, `NOT_REPEATABLE`, never started by owner recovery or self-repair, and only from a
     fresh Fault report with 0x8120 or 0x8130 in `603F`. Its NMT step passes the Reset Communication row. For both
     codes the documented recovery is Reset Communication, then a fault reset (EPFW pp276-277); whether a fault
     reset alone clears them is not stated (EP-G05).
7. SYNC: the drive only consumes SYNC. `1005` is RW but its range is fixed to 0x00000080, so it cannot produce
   SYNC or move its identifier (p70). `1006`, `1007` and `1019` are absent (pp64-67); EP-D03: EPCOM p30 still
   describes a communication cycle period and synchronous window. The drive learns the period only through `60C2`
   (09b). Host SYNC uses prompt 51's producer only under seam S13, with DLC 0, because no counter is documented.
   This stage supplies EPOS4's reviewed SYNC effects: a type-1 RxPDO applies its data at the next SYNC (EPAN p69),
   a type-1 TxPDO transmits, 0x8250 RPDO-timeout supervision is documented for the cyclic modes with its scope open (p279;
   EP-D16), DLC-1 acceptance
   is unknown (EP-G06), and before firmware 0x0170 overlapping PDO and SYNC frames could overflow the CAN Rx queue
   (EPRN p4). If EPOS4 is the first family whose devices act on SYNC, this stage claims and lands the full S13
   gate. Unknown effects refuse with zero SYNC TX. No minimum SYNC period, jitter tolerance or SYNC-to-TPDO
   latency is documented.
8. EMCY: `1014` is 0x80+ID and read only (p72); one frame per error event with bytes 0-1 code, byte 2 `1001` and
   bytes 3-7 always 0 (p265); no `1015` inhibit time; `1003` holds five entries (p69); `603F` the last error
   (p214). An EMCY is a notification; the CiA 402 fault is statusword bit 3.
9. Heartbeat and host-loss settings, as typed settings with readback, never implicit:
   - `1017` producer (U16 ms, default 0, Backup YES) starts immediately when set (p74; EPAN p71); an enabled
     producer on an inactive bus can raise 0x81FF (p278).
   - `1016` consumer, two entries (bits 23-16 node, 15-0 ms; default 0; Backup YES); monitoring starts after the
     first received heartbeat; maxon recommends at least 20 ms above the producer time (p73; EPAN p72). Reject an
     entry naming this drive's own node ID (p73). A nonzero entry naming the host is BLOCKED until seam S11 lands.
     Then the setter needs the S11 producer scheduled and transmitting in the current owner generation with the
     reserved host node ID, and an entry at least 20 ms above the producer's checked period, TX delay under load
     included; the producer is rechecked at hand-off of the `1016` write. Otherwise the setter refuses with zero
     TX. Configured, transmitting and a demonstrated drive reaction (EP-G05) stay separate facts.
   - `1029:01` (firmware 0x0170 and later): 0 changes to Pre-operational if Operational (default), 1 no change;
     there is no Stopped option (p76).
   - `6007`: 2 Disable voltage, 3 quick-stop ramp then disable (default); there is no "no reaction" value (p213).
     Disable voltage from Operation enabled presumably follows `605B` (p15; inference, EP-G05): with the default
     `605B` = 0 the axis may coast. Host-loss evidence reads `605B` whenever `6007` = 2.
   - 0x8130 takes the `6007` reaction and the `1029` NMT change (p277); its recovery is item 6's composite. Node
     guarding (`100C`/`100D`) is absent (pp64-67) though EPCOM pp26, 33-34 mention it (EP-D02): unsupported; no
     RTR guarding frame is sent.
   Reading these settings is not evidence of the drive's reaction to host loss (EP-G05).
10. Bus-level faults 0x8110/0x8111 overrun, 0x8120 passive, 0x8150 collision, 0x81FD bus off, 0x81FE/0x81FF queue
    overflow and 0x8210 PDO length all take the Abort connection reaction (pp266, 276-279): a noisy bus or an
    over-fast TPDO configuration triggers it, and with `6007` = 2 and `605B` = 0 that may coast (inference,
    EP-G05). "Event-triggered PDOs can generate immense loads" (p95): a TxPDO type 255 with inhibit time 0 needs
    an explicit caller policy and a bus-load estimate.
11. Console: `nmt`, `heartbeat`, `pdo`, `network` and `sync` reach an EPOS4 binding only for the admitted
    operations above, with unchanged grammar and meaning, once stage 11 item 1 unblocks the `epos4` console;
    others refuse with the EPOS4 reason.

## Deliver

Generated `Pdo.h` policy consumed by `PdoConfiguration.h/.cpp` and `Communication.h/.cpp` for the EPOS4 rows;
`test/maxon_epos4_pdo_test.cpp`, `test/maxon_epos4_network_test.cpp`; the 0x8120/0x8130 recovery composite
(04 item 8) finished under item 6, with its cases in `test/maxon_epos4_recovery_test.cpp`; owner-backed console parity when the
console is unblocked; coverage, CLI map, `docs/sync.md` and owner guide notes for EPOS4; report
`maxon_epos4_canopen_09.md`.

## Acceptance

Tests cover record subindex limits, the absent event timer refused before TX, every invalid transmission type,
type 253 decoded in read-back but refused for configuration, bit 29 and range checks with identifier 0x000 only
when bit 31 = 1, RxPDO bit 30 preserved, communication-record and mapping writes refused outside Pre-operational,
the three-step mapping with a failure at each step and its partial effect, Start and COB-ID changes refused
without the RxPDO read and the identifier check, every NMT row admitted and refused with zero NMT TX (guard on
and named when off; revocation of S13 approvals before TX; hand-off recheck against a binding change and an
in-flight save; a reset pending until boot-up; the bootstrap under each outcome but CONTRADICTED), the recovery
composite admitted only from a fresh 0x8120 or 0x8130 Fault, NMT not offered as a stop, SYNC refused with zero TX
without a current S13 approval or with an unknown effect, SYNC with DLC 0 only, EMCY with non-zero bytes 3-7
retained, the `1016` own-node rejection, a host `1016` entry refused with zero TX without S11 or within the 20 ms
margin, `1029` gated before 0x0170, `6007` and `1029` closed sets, each withheld write giving zero changing TX, a
cumulative delay giving no trigger TX, and no automatic save, start or reset. Run focused tests, quick
verification, firmware builds where application code changes, and exact-commit CI. Hardware NOT RUN; EP-G02 and
EP-G05 stay open.
