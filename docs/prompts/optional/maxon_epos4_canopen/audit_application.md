# Application of the maxon EPOS4 promptset audit, round 1, 5 December 2026

Each finding of the [round-1 audit](audit.md) was checked against this set at `c16add68`, the
[reference review](../../../reference/maxon_epos4_canopen/review.md), the current shared contract
([canopen_shared](../canopen_shared/README.md) README and 02 at `194fc78b`, shared audit rounds 1-4), prompt 57's
"Identity policy" and the landed state of prompts 61, 63, 64, 65 and 75.

The fixes were applied by four editing agents with disjoint files:
- README, contract, 01-03;
- 04-07;
- 08-12a;
- the pack review.

Each agent rechecked every vendor claim it changed on pages rendered from the local-only originals, and the
lead checked the cross-file edits. Every HIGH and MEDIUM finding was applied, merged with an overlapping finding,
or applied as amended by a lead decision below. A LOW finding was applied when it corrected a value, page, scope
or misleading wording. No finding was rejected and none was deferred.

Nothing was compiled, no source, test, main-sequence prompt or sibling set changed, and no hardware or port was
used. Shared changes are limited to state rows and one naming line ([shared audit application](../canopen_shared/audit_application.md), "Round 5").

## Lead decisions (2026-12-05)

| ID | Question (finding) | Decision |
| --- | --- | --- |
| D1 | Firmware gating (R2-01, R1-07, R3-01) | No firmware lock (prompt 57; Nanotec lead decision 2). The read `1018:03` high word selects only the documented lower-firmware gates of [03 item 3](03_reads_identity.md) (EPRN pp3-9). Each gate refuses only its own operation and names the gate. Other values, including 0x0181 off the Micro row and later releases, run as firmware unqualified under the 0x0180 row. An unread `1018:03` refuses only the gated operations. The application version must be 0 (R3-04). The bootloader state is its own refused identity state (R3-03). A "reviewed firmware only" guard is optional and off by default. |
| D2 | Identity references and outcomes (R1-07, R2-02, R2 lead 1) | Compare documented fields (`1018:01`, the high and low words of `1018:02`, the low word of `1018:03`, `1000`, `2010`), never a composed 32-bit literal. The field layout (EPFW p75) and the EPRN/EPFC values are DOCUMENTED references. Prompt 57's outcomes, vendor-object rule, motion rule, stop exemption (HALT and QUICK_STOP only; NMT never) and bootstrap apply unchanged. A 0x6150 match among declared candidates is UNCONFIRMED and admits by the declaration. |
| D3 | Halt bit 8 and stop words (R1-06, R2-03, R1 lead a, R2 lead 3) | Shared 02 "State transitions" applies in every mode: stop words send 0x010B when halt is set or unknown, and 0x000B only when halt is known clear. EPFW pp14-16 (Table 2-7 codes commands by bits 0-3 and 7 only) give no quick-stop precedence. In CSP, CSV and CST bit 8 has no listed function (blank cells in EPFW p215 Table 6-147; the reviewers called it "reserved", only bit 15 is). That is not "another meaning"; it is recorded as EP-D30 with a first-contact question. HALT is an enable word, admitted only from a fresh Operation-enabled report in PPM/PVM/HMM. Fault reset is admitted only from Fault. The S3 opt-in stays default deny until stage 04's every-state review is written. |
| D4 | Settable guards (R2 lead 8, R2-15, R1 lead i) | On by default, settable per binding (prompt 77 pattern): NMT and restart admission without torque, configuration quiescence, single-master (04 item 3a), foreign SDO/NMT detection (marks evidence unqualified, never blocks a stop), and the PDO-persistence save guard. USB and RS232 access is covered only by the application's declared ownership exception. |
| D5 | Stage structure (R2 lead 2) | No new stages. Vendor paths and the single-master guard fold into 04 item 3a; host loss and S11 fold into 09 item 9. |
| D6 | Seams and S4 (R1 lead c, h) | Seams follow the claim protocol at execution time; none is pre-assigned to this set. Prompts 64 and 65 are software implemented, but the console read path stays Lichuan-typed, so the `epos4` console and common-verb dispatch stay Blocked; registration delivers the API-level probe. |
| D7 | S14 and prompt 61 (R2 lead 5) | `CanBusOwner::admitRpdo` (`842d8605`) is a one-shot frame, not S14. Cyclic setpoint streams extend it under S14. Urgent stops go through SDO; a zero set value is not a stop. |
| D8 | Report naming (R1-27, R1 lead d) | `docs/reports/maxon_epos4_canopen_<NN>.md` and this directory's `PROGRESS.md`. Shared 02's handoff bullet was corrected to the set name. |
| D9 | TxPDO type 253 (R1-17, R6-02, R1 lead e) | Decoded in read-back records only. Configuring it is refused for every family until an owner RTR service exists; S12 stays scoped to node guarding. This supersedes R6-02's bit-30 admission condition. |
| D10 | S9 shared mode and identifier check (R1-25, R2-13, R1 lead f) | With a raw domain on the interface, EPOS4 consumes S9. Its write preflight refuses `2000` and `2001` on a SHARED interface until a contract update keys prompt 63's refusal by profile. A same-bus CANopen identifier check extends `adapters/owner/IdentifierPlan.h`, never a family copy. |
| D11 | First contact (R1-23, R2-16, R1 lead g) | 12A opens no gate. Each question names its evidence path or is NOT RUN; the owning stage's review closes a qualification-only gate. DLC-1 SYNC has no production route. |
| D12 | Stale text | EP-G01 is closed by the owner decision of 2026-12-05 (`c16add68`; originals and extracts local-only). The owner absence ended about 2026-12-04, so absence wording is replaced by COMMON's current bench rules. |
| D13 | Lichuan-typed shared types (R2-14, R2-18, R2 lead 6) | `RuntimeNodeEntry::expectedIdentity` (`examples/common/RuntimeNodeTable.h`) is Lichuan-typed; generalizing it is a shared change claimed by stage 11. `MoveSetup` has `WRITE_ALL` and `REUSE_STORED`; `VERIFIED_CONFIGURED` does not exist. |
| - | R2 lead 7 (PROGRESS row 75 shows Pending although prompt 75 landed) | Outside this set. Reported to the owner, not changed here, because the main-sequence loop maintains `PROGRESS.md`. |

## Amended or narrowed findings

| Finding | Amendment | Evidence |
| --- | --- | --- |
| R2-03 | R2 proposed 0x000B in CSP/CSV/CST. D3 keeps the shared rule in every mode (0x010B with halt set or unknown). | Shared 02 "State transitions"; EPFW p215 (blank bit 8 cells); EP-D30 |
| R3-01 | Lower firmware gates individual operations, never the identity (D1). | EPRN pp3-9 |
| R3-05 | The DIP and termination facts are scoped to the Compact 50/5 CAN. Module pins B29-B34 are cited at EPHW pp23-24, 73-74. The proposed "Module needs external termination" was not written, because EPHW p72 gives only the general 120 ohm rule. | EPHW pp23-24, 72-74 |
| R6-02 | Superseded by D9: type 253 is refused, not admitted under a bit-30 condition. | D9 |
| R7-13 | The touch-probe exclusion lists `60B8`-`60BB`, `60D0`, `60D5` and `60D6`, not the range `60D0`-`60D6`, which would include objects that do not exist. | EPFW p67 |
| R2-13 | D10 replaces the proposed rename: one check extending prompt 63's `IdentifierPlan`. | `adapters/owner/IdentifierPlan.h` |

## Dispositions

"Applied" means the proposed fix or an equivalent wording is in the named files. "Merged" names the finding whose
text carries it.

### R1 (shared contract)

| Finding | Disposition | Where |
| --- | --- | --- |
| R1-01 | Applied | 02b items 2-3 (explicit `DriveProfile` values, one lookup, Lichuan migration) |
| R1-02 | Applied | 02b; 04 items 1a and 6 (default deny until the every-state review); README |
| R1-03 | Applied, merged with R2-07 | 02b (S13 default deny, zero SYNC and NMT TX tests); README |
| R1-04 | Applied | 02b (S10 `NONE` through the lookup); 02 |
| R1-05 | Applied | 04 item 8 (Blocked until 09's NMT admission); 09 NMT table; README |
| R1-06 | Applied, merged with R2-03 | 04 item 1a (source-state and intent table); 06; 07 |
| R1-07 | Applied, merged with R2-01, R2-02, D1, D2 | execution contract "Identity and applicability"; 03 items 2-3; 01 coverage columns |
| R1-08 | Applied, merged with R2-09 | 06 item 3 (reuses Lichuan's finite-velocity design) |
| R1-09 | Applied, merged with R2-09 | 07 (homing as a host-ended run) |
| R1-10 | Applied | 09 item 7 (S13); 09b; README |
| R1-11 | Applied, merged with R2-05, D7 | 09; 09b item 5 (owner retires setpoints, SDO urgent stop) |
| R1-12 | Applied | 02b (separate interfaces, negative one-interface tests); 11 |
| R1-13 | Applied; R1-30 and R2-17 merged | 02 item 7; 02b; 11 (no `library.json` or `EXPORTS` edits; prompt 65 layout) |
| R1-14 | Applied, merged with R2-11, R6-12, D4 | execution contract "Owner, bus and safety rules"; 04 item 3a |
| R1-15 | Applied, merged with R2-06 | 09 item 9 (S11); 06 item 4; 11; 12a |
| R1-16 | Applied, merged with R2-04 | 09 NMT table (effects, revocation, hand-off recheck, bootstrap); 10 |
| R1-17 | Applied as D9 | 02; 09; execution contract |
| R1-18 | Applied, merged with R2-14, D6 | 02b (S6 rules; console Blocked); 03; 11 |
| R1-19 | Applied | 01; 02; 02b; 09; 09b; 11; README (claim protocol) |
| R1-20 | Applied | 02 (`TYPE_CODES` from EPFW with page and EP-G02) |
| R1-21 | Applied | 02b acceptance |
| R1-22 | Applied | execution contract (write preflight, one deadline); 01 coverage columns; acceptances of 04-10 |
| R1-23 | Applied, merged with R2-16, D11 | 12a (evidence-path column, restoration rule, opens no gate) |
| R1-24 | Applied | README stage table and seam paragraph; status lines of 04-10 |
| R1-25 | Applied as D10 | execution contract; README; 10; 11 |
| R1-26 | Applied | README (shared rules from 01) |
| R1-27 | Applied as D8 | execution contract; report names in 04-12 |
| R1-28 | Applied | execution contract |
| R1-29 | Applied | review section 15 |
| R1-30 | Merged into R1-13 | 02b |

### R2 (sibling families and main sequence)

| Finding | Disposition | Where |
| --- | --- | --- |
| R2-01 | Applied as D1 | execution contract; 03 item 3; README; 04; 05; 06; 07 (per-operation gates) |
| R2-02 | Applied as D2 | execution contract; 03 item 2; 04; 05; 06; 07 |
| R2-03 | Applied as amended (D3) | 02 codec constant 0x010B; 04 item 1a; 06; 07 |
| R2-04 | Applied | 09 NMT table; 04 item 8; 10; execution contract guard (D4) |
| R2-05 | Applied | 09; 09b; 04 (rows for modes 8-10 only after 09b admits them) |
| R2-06 | Merged into R1-15 | 09 item 9 |
| R2-07 | Merged into R1-01..R1-04 | 02b |
| R2-08 | Applied | 10 item 5 (save reservation, PDO-persistence guard); execution contract |
| R2-09 | Applied | 06; 07; 09b (lease as a timed run) |
| R2-10 | Applied | 05 (predecessor: the acknowledged 0x000F, then a fresh bit 12 = 0) |
| R2-11 | Applied, merged with R1-14 | execution contract; 04 item 3a |
| R2-12 | Applied | 07 item 7a (pure predicate after 03, before 05's first move); 05; 06; README |
| R2-13 | Applied as D10 | execution contract; 09; 10; 11 |
| R2-14 | Applied, merged with R1-18, D13 | 02b; 11 |
| R2-15 | Applied (D4) | 08 item 3; execution contract |
| R2-16 | Merged into R1-23 | 12a |
| R2-17 | Merged into R1-13 | 02; 11 |
| R2-18 | Applied | 05; 06 (`WRITE_ALL`/`REUSE_STORED`) |
| R2-19 | Applied | README; 01; 09; 09b; 11 |

### R3 to R7 (vendor data)

| Finding | Disposition | Where |
| --- | --- | --- |
| R3-01 | Applied as amended (D1) | README; 03 item 3 gate table |
| R3-02 | Applied | README; 03; 08 item 5 (per-object gates) |
| R3-03 | Applied | execution contract; 03 (bootloader state) |
| R3-04 | Applied | execution contract; 03 |
| R3-05 | Applied as amended | 02b; execution contract "Hardware"; 10; 12a |
| R3-06 | Applied | README; 01 |
| R3-07 | Applied | 01; 03 |
| R3-08 | Applied, with R6-06 | 03 (LSS at EPRN p5) |
| R3-09 | Applied | review |
| R4-01 | Applied | 04 (fault reset only from Fault) |
| R4-02 | Applied | 04 (the `30E0` standstill and brake hazard carried in evidence); 08; review |
| R4-03 | Applied | 04 (enable from Quick stop active refused); 12a Q7 |
| R4-04 | Applied | 04 item 7a (recovery class per `603F` code) |
| R4-05 | Applied | 04; 08 (host-operated GPIO brake; `60FE` never written) |
| R4-06 | Applied | 04; 12a Q3 |
| R4-07 | Applied | 04; 06; 09; 12; 12a |
| R4-08 | Applied | 04 (Table 2-6, EPFW pp15-16) |
| R4-09 | Applied | 02; 04; 08 (EPRN p3; EPFW p288) |
| R4-10 | Applied | execution contract; 04; review |
| R4-11 | Applied | execution contract; 04; 09; review |
| R4-12 | Applied | 04 (PPM footnote, EPAN p141, kept as a conservative host minimum); review |
| R5-01 | Applied | 05; 06 (`607F` and `3000:06` in velocity units) |
| R5-02 | Applied | 05 (no gear in the first subset) |
| R5-03 | Applied | 05 item 10; 07 (EP-D31; out-of-range targets rejected before TX) |
| R5-04 | Applied | 05 (`6062` basis); 12a Q5 |
| R5-05 | Applied | 05 (bit 12 handshake order) |
| R5-06 | Applied | 07 (method gate table) |
| R5-07 | Applied | 06 |
| R5-08 | Applied | 09b |
| R5-09 | Applied | 05 (ranges per object) |
| R6-01 | Applied | 02; 09 (Pre-operational for all PDO configuration) |
| R6-02 | Applied as amended (D9) | 02; 09 |
| R6-03 | Applied | 10 item 4 (EP-D32 and the broadcast NMT Stop side effect) |
| R6-04 | Applied | 10 (save refused between restore and restart) |
| R6-05 | Applied, with R7-14 | 10 item 6 |
| R6-06 | Merged into R3-08 | 03 |
| R6-07 | Applied | 10; review |
| R6-08 | Applied | review |
| R6-09 | Applied | 09; review EP-D01 |
| R6-10 | Applied | 02; 09 |
| R6-11 | Applied | 02b; 03; 10 (node 255 default from 0x0170) |
| R6-12 | Merged into R1-14 | execution contract; 11 |
| R7-01 | Applied | README; 01; 08; review |
| R7-02 | Applied | 08 item 4; review |
| R7-03 | Applied | 08; review |
| R7-04 | Applied | 08; 05; 06 |
| R7-05 | Applied | 08 |
| R7-06 | Applied | 08 (EPFW p168: before 0x0170 the unit is uA/(rad s)) |
| R7-07 | Applied, with R3-02 | 01; README; 03; 08 |
| R7-08 | Applied | 01; 08; review EP-D29 |
| R7-09 | Applied | 08; review |
| R7-10 | Applied | 08 (one function per input) |
| R7-11 | Applied | 08 item 4 (`60A9` invalidates cached velocities) |
| R7-12 | Applied | README; 01 |
| R7-13 | Applied as amended | 01; 08 |
| R7-14 | Applied, with R6-05 | 10; review |
| R7-15 | Applied | 08; review |
| R7-16 | Applied | 08; review |
| R7-17 | Applied | 01; 02; review (`3012:0D` UNSIGNED64) |

## Review changes

The [review](../../../reference/maxon_epos4_canopen/review.md) now has a section 16, "Audit round 1 corrections
(2026-12-05)". It lists each old claim, the rendered-page evidence and the replacement, with the finding ID. The
pack README names EP-D01 to EP-D34. Every R3-R7 finding with a review-side location is applied there; R7-10 is
applied in part, as the one-function rule in section 12, and its validation rule is in 08. New discrepancies:

| ID | Summary | Owner stage |
| --- | --- | --- |
| EP-D28 | EPAN pp144-145 print "[1 ms]" as the `60C2` default; EPFW p241 gives 0 (off), range 0-100 | 09b |
| EP-D29 | `3012` declares highest subindex 13 (p156), but 0x01-0x03 and 0x05-0x0E are described; the `3012:03` default 0x001 conflicts with Table 6-121 (p158) | 08a |
| EP-D30 | Controlword bit 8 in CSP/CSV/CST: blank cells in Table 6-147 (p215); Table 2-7 (p16) codes commands by bits 0-3 and 7; no quick-stop precedence (pp14-16) | 04 (D3; 12a Q10) |
| EP-D31 | A PPM target outside `607D`: clamped (pp22, 45, 227) against error 0x8A82 (p280) and p227's "An error is launched" | 05 |
| EP-D32 | LSS only in Stopped (EPCOM pp33, 35) against LSS during initialization (p32); also, a node-0 Stop stops every node (p33) | 10 |
| EP-D33 | EPAN p59 names only the data recorder as needing segmented SDO, but `1008` is 5 bytes (EPFW p70) and `2100:01` and `3012:0D` are UNSIGNED64 | 03 |
| EP-D34 | `30A1:09` default 0xFA040300 is described as uA/(rad s) with the symbol uA*s/rad (p170), and its code decodes as uA/s (pp17-18); the `30A1:02` unit is unresolved | 08d |

Lead follow-ups after the four returns:
- Module pins B29-B34 are cited at EPHW pp23-24, 73-74, rechecked by rendering p23 (B29, B30).
- Bit 8 in CSx is called a blank cell, not "reserved" (09b; this file), rechecked on a render of EPFW p215.
- 08 carries the EP-D34 caveat and reports the raw unit code.
- 03 cites EP-D33 for the segmented `1008` read.
- 12 reconciles EP-D01..EP-D34.
- The contract's settable-guard list names the stage 10 PDO-persistence guard.
- The README stage-11 cell adds prompts 61 and 63.

## Open evidence questions added this round

These questions are new from this round. They are carried in 12A or in the review and stay unresolved until
evidence exists:
- the drive's reaction to 0x010B and 0x000B in CSP, CSV and CST (EP-D30, 12a Q10);
- whether transition 4 or 16 re-applies a retained `607A`/`60FF` or resumes an interrupted PPM positioning
  (12a Q7; refused until answered);
- whether a PPM target outside `607D` is clamped or raises 0x8A82 (EP-D31; unmeasured, because stage 05 rejects such
  targets before TX);
- what `3202:01` "active" means against the STO wiring (12a Q3);
- whether a fault reset alone clears 0x8120 or 0x8130 (EP-G05);
- what the controller holds after the quick-stop ramp (EP-G07);
- EPAN Table 7-64 lists 0x000F among the words that stop homing, while EPFW p29 defines only the bit-4 edge
  (the profile never uses 0x000F as a stop);
- the drive's reaction to a duplicate `3142` or `3161` function assignment;
- whether a `60A9` or `30A1:09` write rescales stored values;
- what `60FE` bit 0 = 1 means physically;
- whether communication-record writes are refused in Operational, and whether TxPDO COB-ID bit 30 = 0 is
  accepted;
- what a save does between a restore and the restart (the refusal is inferred from EPFW p72);
- whether LSS reaches a node outside Stopped (EP-D32);
- the mapping of EPRN p4's 0x0170 wording to `2201`, `3201:04`, `3203:01` and encoder index type 3, and of the
  0x0160 "STO state display" to `3202`; both inferred;
- the feature content of 0x0161 on CAN rows (EPRN p5);
- the abort codes for reads in the bootloader state (EPAN p48 lists only the accessible objects);
- Module 50/5 termination beyond EPHW p72's general rule.

## Consistency review

After the four fix returns, one read-only review checked the edited files against each other and against this
file. It found 8 medium and 10 low inconsistencies, all fixed in this round:
- the `epos4` console routes of 03-07 now wait for stage 11 item 1 (Blocked until then);
- the README names node guarding, not TPDO RTR, as the S12 trigger (D9);
- the contract and 12 name the single-master guard of 04 item 3a with the other settable guards;
- 08's quiescence guard covers 07's homing settings, `607D` and 09 item 9's settings, with move setup inside an
  admitted motion operation exempt;
- 09 leaves the 0x8250 RPDO-timeout scope open (EP-D16), and 10's Stopped-row admission follows the contract;
- the EP-D28..EP-D34 owners match between 01, the owning stages and this file;
- 08 lists `60D0`, `60D5`, `60D6` individually, and `6007` belongs to 09 item 9;
- Table 2-7 codes the commands by controlword bits 0-3 and 7 (p16; p215), not bits 0-7;
- the firmware summaries cite EPFW pp287-294 and add the 0x0150 encoder index supervision and the 0x0170 SSI
  virtual-index homing and encoder index type 3 (inferred);
- smaller citation, report-name and codec-list corrections in 02, 02b, 03, 09, 12a and the review.

## Checks

Run on the working tree and the staged index before the commit, 2026-12-05:
- `python scripts/check_promptset.py`: `errors: []`;
- `python scripts/check_promptset.py --check-git-ref INDEX`: `errors: []`;
- `python scripts/check_promptset_test.py`: 27 tests OK;
- `git diff --check`: clean.

The commit is checked again with `--check-git-ref HEAD` and the test suite in a clean detached worktree before
push. Nothing is compiled: this round changes documentation only, so remote CI is not dispatched. No vendor
original or extract is staged; they stay local-only.
