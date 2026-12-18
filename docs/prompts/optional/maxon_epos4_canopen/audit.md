# Audit of the maxon EPOS4 CANopen promptset, round 1, 5 December 2026

This is a condensed, faithful index of seven independent read-only reviews. The reviews are untrusted reviewer
input. The verified dispositions are in [audit_application.md](audit_application.md). Line numbers refer to the
files at the audited revision, before the revision that applied the findings.

| Field | Value |
| --- | --- |
| Revision | `main` at `c16add68` (promptset, pack README, review and SOURCES.json as first committed) |
| Method | Seven parallel read-only review agents of the maintainer's coding assistant, each with one scope (below). They used no external auditor service. Each checked vendor claims on pages rendered from the local-only originals with PyMuPDF; text extracts served only to locate pages. No repository file was changed, no state-changing Git command ran and no hardware was used. |
| Requirements | [canopen_shared](../canopen_shared/README.md) README, 01 and [02](../canopen_shared/02_profile_integration_contract.md) as of `194fc78b`, with the shared audit rounds 1-4; [prompt 57](../../archive/v2/57_regular_drive_operations.md) "Identity policy"; prompts 61, 63, 64, 65 and 75 as landed; sibling family sets and their audit applications |
| Sources | The [reference pack](../../../reference/maxon_epos4_canopen/README.md): EPFW (Firmware Specification rel13740), EPCOM (Communication Guide rel13604), EPAN (Application Notes rel13581), EPFC, EPHW, EPRN, EPSRN, EPEDSG, EPEDS; originals local-only |

Root cause found by R1: the set matches the first shared draft (`d3d67404`, 2026-11-19 17:07). None of the later
shared revisions reached it.

Totals: 108 findings. 28 HIGH, 47 MEDIUM, 33 LOW.

## R1: reconciliation with canopen_shared (30 findings)

| ID | Severity | Location | Finding |
| --- | --- | --- | --- |
| R1-01 | HIGH | 02b items 2-3 | S1/S2 written as a free relation. Shared 02 requires explicit nonzero `DriveProfile` values, one pure lookup with a protocol match, and a migration of Lichuan callers |
| R1-02 | HIGH | 02b, README, 04 item 6 | S3 written as a per-profile table reviewed from three states. Shared 02 requires a per-binding opt-in, default deny in the S2 commit, and a review from every reachable state |
| R1-03 | HIGH | 02b | S13 default deny (SYNC, node-0 NMT, targeted NMT at the owner entry point) missing; only a console refusal |
| R1-04 | HIGH | 02b, 02 item 3 | S10 (`NONE` reuse default through the S2 lookup) is stated but not landed or tested |
| R1-05 | HIGH | 04 item 8 | The 0x8120/0x8130 recovery sends NMT 0x82 in stage 04, before EPOS4's NMT stage and outside S13 revocation and hand-off rules |
| R1-06 | HIGH | 04 items 3, 5; 06; 07 | Fixed word scripts instead of a source-state and intent table. HALT 0x010F can enable from Switched on, stop words clear a set halt bit, and 0x011F after 0x001F gives no new edge |
| R1-07 | HIGH | 03; execution contract | "A mismatch refuses dependent work". Prompt 57 outcomes, vendor-object rule, stop exemption and invalidators are missing |
| R1-08 | HIGH | 06 item 3 | Timed velocity builds a new timer instead of reusing Lichuan's `durationUs`/`requiredStopBudgetUs`/`needsStop` design; no stop path for both route states |
| R1-09 | HIGH | 07 | Homing is not a host-ended run: no latest interruption time, no stop budget, no stop path |
| R1-10 | HIGH | 09, 09b, README | Host SYNC used without S13 approval of the whole bus population and its SYNC effects |
| R1-11 | HIGH | 09, 09b, 12a | RPDO set values without S14. "Target 0 at lease end" is not a stop; urgent stops go through SDO |
| R1-12 | HIGH | 02b item 9 | Positive mixed Lichuan/EPOS4 test on one interface before the recorded analysis; shared 02 requires separate interfaces by default |
| R1-13 | HIGH | 02 item 7, 02b item 10 | Edits `library.json` and `check_repository.py` `EXPORTS`, which must stay unchanged; prompt 65's two-archive layout ignored |
| R1-14 | MEDIUM | execution contract; 04 | Ownership premise missing: EPOS Studio, the USB/RS232-to-CAN gateway (EPCOM p45) and input function 27 act outside the owner |
| R1-15 | MEDIUM | 09, 06, 11, 12a | The `1016` host-heartbeat entry has no S11 producer and no period check |
| R1-16 | MEDIUM | 09, 10 | NMT per-command effects, hand-off recheck, revocation and the prompt 57 bootstrap Enter Pre-operational missing |
| R1-17 | MEDIUM | 02, 09, review | TxPDO type 253 needs RTR, which the owner never sends (S12 is node-guarding only) |
| R1-18 | MEDIUM | 02b item 7 | S6 console and JSONL rules incomplete; consoles must stay Blocked before S4 is profile-neutral |
| R1-19 | MEDIUM | 01, 02, README | Seam claim protocol (record a claim before the first shared edit) missing |
| R1-20 | MEDIUM | 02 | `TYPE_CODES` may extend from the firmware specification where no EDS exists (shared 01) |
| R1-21 | MEDIUM | 02b acceptance | Registration acceptance lacks the no-identity-outcome rule, the reviewed probe read effect, one-interface negative tests and the default-deny tests |
| R1-22 | MEDIUM | 01, 04-10 | Write preflight against `review.write_policy` and one operation deadline not stated or tested |
| R1-23 | MEDIUM | 12a | First-contact questions lack evidence paths; DLC-1 SYNC has no production route; "gate updates" contradict "never opens a gate" |
| R1-24 | MEDIUM | README | Seam list and dependency cells omit S10-S14 and the landed S9, S4 and S5 state |
| R1-25 | LOW | README, 10, 11 | S9 shared mode refuses Lichuan's communication indices only, not EPOS4's `2000`/`2001`; stage 11 could copy `IdentifierPlan` |
| R1-26 | LOW | README | Shared rules apply from 01, not only from 02b |
| R1-27 | LOW | execution contract | Report naming uses the set name |
| R1-28 | LOW | execution contract | SOFTWARE COMPLETE wording |
| R1-29 | LOW | review section 15 | Implementable list omits its S11-S14 dependencies |
| R1-30 | LOW | 02b | Source-list instruction superseded by R1-13 |

## R2: sibling families and the main sequence (19 findings)

| ID | Severity | Finding |
| --- | --- | --- |
| R2-01 | HIGH | Firmware lock: unknown or later firmware and an unread `1018:03` refuse everything, against prompt 57 and the Nanotec no-lock decision |
| R2-02 | HIGH | Identity does not consume prompt 57's outcomes and stop exemption; Disable operation and Shutdown must not be exempt |
| R2-03 | HIGH | Stop words clear a set halt bit (EPFW pp23, 26: bit 8 = 0 continues motion); no state and intent table |
| R2-04 | HIGH | Targeted NMT and Reset Node have no admission; NMT Stop on a moving axis leaves no SDO stop path |
| R2-05 | HIGH | Cyclic modes built without S13 and S14; prompt 61's `admitRpdo` is one-shot, not S14 |
| R2-06 | MEDIUM | `1016` setter without S11 |
| R2-07 | MEDIUM | Registration omits the default denies and the no-identity-outcome rule |
| R2-08 | MEDIUM | Save has no reservation and no PDO-persistence guard |
| R2-09 | MEDIUM | Timed runs, homing and the cyclic lease lack the shared stop-path rules |
| R2-10 | MEDIUM | PPM trigger has no controlword predecessor (exactly 0x000F) |
| R2-11 | MEDIUM | Vendor command paths (input functions 27/28, the gateway) and the single-master guard missing |
| R2-12 | MEDIUM | Limit admission lands after the first motion routes |
| R2-13 | MEDIUM | Identifier check late, named like prompt 63's `IdentifierPlan`, likely copied |
| R2-14 | MEDIUM | Stage 11 and the console ignore what prompts 64 and 75 landed; `RuntimeNodeEntry::expectedIdentity` is Lichuan-typed |
| R2-15 | MEDIUM | No configuration quiescence guard for settings writable while enabled |
| R2-16 | MEDIUM | First-contact questions lack evidence paths and a restoration boundary |
| R2-17 | LOW | Package instruction wrong (`library.json`, `EXPORTS`) |
| R2-18 | LOW | `VERIFIED_CONFIGURED` does not exist (`MoveSetup` has `WRITE_ALL`, `REUSE_STORED`) |
| R2-19 | LOW | Consumed-prompt list misses 52, 56, 59, 61, 63, 78 |

R2 also listed eight lead questions. They are answered in the application's lead decisions.

## R3: identity, variants, firmware rows and hardware (9 findings)

| ID | Severity | Finding |
| --- | --- | --- |
| R3-01 | HIGH | Firmware rows below 0x0170 miss gates; EPRN pp5-9 history: CSP 0x0130; CSV, gear, current-threshold homing, drpm and unreferenced soft limits 0x0140; dual loop and micro-rpm 0x0150; LSS, touch probe, analog set value and STO display 0x0160; first edition 0x0110 |
| R3-02 | MEDIUM | More 0x0170 objects (`2201`, `3201:04`, `3203:01`, `30A2:05`, `30A1:09`); `30A1:02` unit change (EPFW p168) |
| R3-03 | MEDIUM | Bootloader identity (`1000` = 0x12E, `1018:03` = 0, EPAN p48) not handled |
| R3-04 | MEDIUM | Application version (low word of `1018:03`) must be 0 for standard firmware |
| R3-05 | MEDIUM | DIP switch and termination facts apply only to the Compact 50/5 CAN; Module rows use motherboard pins (EPHW pp23-24, 72-73) |
| R3-06 | LOW | `10F3` is EtherCAT-only |
| R3-07 | LOW | `60E3` is on EPFW p244; homing-method page citation |
| R3-08 | LOW | LSS firmware gate is on EPRN p5 |
| R3-09 | LOW | EPAN p59 segmented-SDO note too narrow |

## R4: device control, stops, faults and brake (12 findings)

| ID | Severity | Finding |
| --- | --- | --- |
| R4-01 | HIGH | Fault reset has no admission state; its first word 0x0000 in Operation enabled is Disable voltage (coast with `605B` = 0) |
| R4-02 | HIGH | The `30E0:03` standstill timeout can close the holding brake on a moving shaft (EPFW pp185-187, 193); 65535 disables the timeout; a window of 0xFFFFFFFF disables detection |
| R4-03 | MEDIUM | Enable ignores Quick stop active; transition 16 can resume motion |
| R4-04 | MEDIUM | Recovery classes per `603F` code (EPFW pp267-282), not only 0x8120/0x8130 |
| R4-05 | MEDIUM | A GPIO brake (function 0, `60FE` bit 0) is host-operated, not drive-operated |
| R4-06 | MEDIUM | `3202:01` "active" is not "powered"; the object is absent on the Disk and Micro rows |
| R4-07 | MEDIUM | The `6007` = 2 host-loss reaction depends on `605B` |
| R4-08 | LOW | Transitions are in Table 2-6 (EPFW pp15-16) |
| R4-09 | LOW | The `605D` firmware gate is cited to EPRN p3 and EPFW p288 |
| R4-10 | LOW | "Holding torque" is stronger than the source |
| R4-11 | LOW | For 0x8120/0x8130 a recovery is documented, not that a reset alone fails |
| R4-12 | LOW | The 1 ms spacing is a PPM-table footnote only |

## R5: units and motion modes (9 findings)

| ID | Severity | Finding |
| --- | --- | --- |
| R5-01 | HIGH | Velocity requests must be compared with `607F` and `3000:06` in velocity units, not `6080`/`3003:03` (rpm) |
| R5-02 | HIGH | The first subset must have no configured gear (`3000:02` bit 12 = 0) |
| R5-03 | HIGH | A PPM target is clamped to `607D` (EPFW p227, p22) against error 0x8A82 (p280). Reject out-of-range targets; bit 10 is not completion after clamping |
| R5-04 | MEDIUM | The relative basis is the position demand value (Figure 3-6, p22) |
| R5-05 | MEDIUM | Bit 12 handshake prerequisites (p24, Figure 3-7) |
| R5-06 | MEDIUM | SSI virtual-index homing needs firmware 0x0170 |
| R5-07 | LOW | PVM bit 11 covers I2t, current or maximum velocity (p216) |
| R5-08 | LOW | The CST pages have no "PDO only" statement |
| R5-09 | LOW | Abort 0x06090030 applies to `607B` only; ranges are per object |

## R6: network services, PDO, timing and persistence (12 findings)

| ID | Severity | Finding |
| --- | --- | --- |
| R6-01 | MEDIUM (close to HIGH) | Pre-operational is required for all PDO configuration (EPAN p67), not only mapping |
| R6-02 | MEDIUM | TxPDO type 253 needs COB-ID bit 30 = 0; the defaults have bit 30 = 1 |
| R6-03 | MEDIUM | LSS conflict (EPCOM p35 against p32) and the broadcast NMT Stop side effect |
| R6-04 | MEDIUM | Save between restore and restart not addressed |
| R6-05 | LOW | `3000:05`/`:06` are Backup NO (read-only) |
| R6-06 | LOW | LSS firmware gate is on EPRN p5 |
| R6-07 | LOW | `2000`/`2001` changes need store and restart |
| R6-08 | LOW | Segmented-SDO note too narrow |
| R6-09 | LOW | EPCOM p34 contradicts its own Table 3-13 (extend EP-D01) |
| R6-10 | LOW | Invalid COB-ID case unconstrained |
| R6-11 | LOW | Node 255 after restore needs firmware 0x0170 |
| R6-12 | LOW | The USB/RS232-to-CAN gateway (EPFW p62) is not in the ownership rules |

## R7: object ledger and drive settings (17 findings)

| ID | Severity | Finding |
| --- | --- | --- |
| R7-01 | HIGH | `3161` values 8/9 select the analog set value and zero `60B1`/`60B2` (EPFW p199) |
| R7-02 | HIGH | A `6402` write changes `3000:01` (p134); it is a sensor-configuration write |
| R7-03 | HIGH | `2201:01` above `2201:02` auto-adjusts it (p132) |
| R7-04 | HIGH | `3000:06` is read-only |
| R7-05 | MEDIUM | `3000:04` bits 8/9 are supervision bits |
| R7-06 | MEDIUM | `30A1:09` is a unit selector |
| R7-07 | MEDIUM | The 0x0170 objects are missing from the firmware rows |
| R7-08 | MEDIUM | `3012` highest subindex against described subindices and defaults (new discrepancy) |
| R7-09 | MEDIUM | `30E0` sentinel values |
| R7-10 | MEDIUM | One function per digital input |
| R7-11 | MEDIUM | A `60A9` write invalidates cached velocity values |
| R7-12 | MEDIUM | `10F3` is EtherCAT-only |
| R7-13 | MEDIUM | Excluded-disposition coverage rows |
| R7-14 | LOW | Backup list fixes (no `6082`; `6068` is YES) |
| R7-15 | LOW | Citations |
| R7-16 | LOW | Wording; raw "YES" mappings |
| R7-17 | LOW | `3012:0D` is UNSIGNED64 |
