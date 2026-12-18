# 01 — Evidence intake, object ledger and coverage

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. The pack's originals and extracts are local-only (EP-G01, closed by the owner decision of
2026-12-05). Do not redownload unchanged originals, run vendor tools or confuse the review with an implemented
profile.

## Work

1. Execute [canopen_shared 01](../canopen_shared/01_existing_code_and_tooling.md) for this family: record HEAD,
   dirty state and PROGRESS rows 17, 18, 51, 52, 53, 55, 56, 57, 59, 61, 63, 64, 65, 73, 75, 77 and 78; the
   MotorControl-RS audit row; the FieldCore-node boundary note. Classify every row and name the seams this family
   needs, with whether another family claimed or landed each first ([seam table](../canopen_shared/README.md)).
   Establish the protocol from EPCOM p21, p24 and EPFW p13, p61 (CiA 301 V4.2, 305 V3.0, 306 V1.3, 402 V4.0;
   11-bit frames only), not from the product name. Record EP-D04 (EPAN pp49, 73 say CiA 402 V3.0) as informative
   only.
2. EP-G01 is closed by the owner decision of 2026-12-05 (`c16add68`): the pack README, review and SOURCES.json are
   committed; the 13 originals and 10 extracts stay local-only (`retention: local_only`, Git-ignored), because
   maxon reserves all rights and this repository is public. Before citing a file, `python scripts/check_promptset.py`
   checks the present originals against SOURCES.json sizes and SHA-256. A checkout without them downloads each
   original from its SOURCES.json `url`; a download that does not match becomes a new source row beside the old
   one. Never commit an original or extract: run `python scripts/check_promptset.py --check-git-ref INDEX` before
   and `--check-git-ref HEAD` after any commit that touches the pack or ledger. `.gitattributes` already marks
   `/docs/reference/** -text`; the checker finds the manifest by its `docs/reference/*/SOURCES.json` glob. Add one
   row to the [deferred table](../../README.md#deferred-to-owner-return) for EP-G02 ("export the EPOS4 EDS with EPOS
   Studio for the actual drive or its firmware registration, with no live binding on that drive; inferred name
   `maxon_motor_EPOS4_0180h_6150h_0000h_0000h.eds`"), then continue host work.
3. Reconcile older EPOS4 records: the EP row of [drive_contrasts.md](../../../reference/drive_contrasts.md) says the
   Firmware Specification is remote-only with no hash; `docs/reference/multidrive/SOURCES.json` keeps null hashes;
   the [prompt 46 source review](../../../audit/PROMPT_46_CONTRAST_SOURCES.md) read SHA-256 `66fe32f1...e64f`, equal
   to the retained EPFW. Point those rows at the local-only original and its SOURCES.json hash. The test-only
   EPOS4 contrast in `test/multidrive_contract_test.cpp` stays test-only; re-cite its pages against the retained
   file. The profile never takes a fixture value as evidence.
4. Reopen on rendered pages every table the ledger encodes: the object list EPFW pp64-67 and object tables
   pp68-260, option codes pp213, 217-219, unit codes pp234-236, PDO records pp82-107, homing methods p232 and
   `60E3` p244, error table pp265-281, firmware history pp287-294 and EPRN pp1-9, DIP tables EPHW pp41-43,
   variants EPFC pp8-12.
5. Create `docs/reference/maxon_epos4_objects.json`, schema 2 per canopen_shared 02, from the Firmware
   Specification because no EDS exists. Record these adaptations in its `purpose` and the report:
   - `raw_fields` hold the Firmware Specification table fields (Name, Index, Subindex, Data type, Access type,
     Default value, Value range, PDO mapping, Backup) with `source_refs` to the EPFW page. `access_eds`,
     `low_limit_eds`, `high_limit_eds`, `default_eds` and `pdo_mapping_eds` stay null, and `review.gate_ids`
     includes `EP-G02`, until a hashed EDS for the same hardware and firmware is reconciled. A raw PDO mapping
     "YES" (for example `3012:06`, p159; `3012:0C`, p163), which is neither of the TXPDO and RXPDO codes of p64,
     stays raw and gets no direction until EP-G02.
   - `scopes` has one entry per hardware row of the [README](README.md) scope, keyed by order number and
     hardware word, plus firmware-gate rows for the gated objects of [03 item 3](03_reads_identity.md)
     (EPRN pp3-9): from 0x0180 `605D`, `607C`, `60B2` in CSV; from 0x0170 `1029`, `6067`/`6068` in PPM/HMM,
     `30A1:09`, `30A2:05` and, inferred from the EPRN p4 wording, `2201`, `3201:04`, `3203:01` and encoder index
     type 3 of `3010:02`/`3020:02`; the earlier gates as 03 lists them. A firmware-gate row gates only its own
     objects and never locks the profile (execution contract "Identity and applicability"). Hardware-specific
     ranges, defaults and absences (for example EPFW pp55, 59, 132-133, 146-147, 194-197, 210-212) are per-scope
     values, never a family default. Complete the Compact 50/5 CAN scope first; other rows may stay `unreviewed`
     with that disposition stated.
   - Each entry records the Backup flag (EPFW p64), which stage 10 uses for persistence scope, and whether it is
     "only available if the active fieldbus is CANopen" (EPFW pp64-65). EtherCAT-only objects (`10F3`,
     `1C00`-`1C33`, `2101`, `F000`-`F050`; EPFW pp64-67) are entries with disposition `excluded_fieldbus`.
   - Functions the promptset does not implement get disposition `excluded` with a reason: the analog set value
     (`3170`, `3171` and the `3161` values 8 and 9, EPFW p199); touch probe (`60B8`-`60BB`, `60D0`, `60D5`,
     `60D6`, p67, and input function 26, p190); RS232/USB (`2002`, `2005`, `2006`, p65); program control
     (`1F50`, `1F51`); auto-tuning; the modes absent from `6502` (p257).
6. Cover every object in EPFW pp64-67 and every subindex. Record the declared highest subindex and the described
   subindices separately; an undescribed subindex is a row with disposition `undocumented`, never generated (for
   example `3012`, EP-D29). Prose-only functions go in `manual_only`: the maxon controlword sequences (EPAN
   pp140-147), the documented Reset Communication before a fault reset for 0x8120/0x8130 (EPFW pp276-277), the
   PDO mapping procedure (pp86, 100), LSS services (EPCOM pp35-40), brake timing (p194), standstill waits
   (pp185-187), automatic bit-rate detection (EPAN p57, p71), auto-tuning through EPOS Studio only (p267), the EDS
   export (EPEDSG p1). Each row gets `owner_prompt` naming this family's stage ID.
7. Enter every discrepancy of the [review](../../../reference/maxon_epos4_canopen/review.md) in `conflicts` with every
   original claim under the hash guard and the owner stage below: EP-D01..EP-D27 and the later entries recorded
   there, including EP-D28 (EPAN pp144-145 print "[1 ms]" as the default of `60C2` in the CSP and CSV tables,
   while EPFW p241 gives `60C2:01` default 0, interpolation off). None is resolved by this stage; extracts and
   originals stay unchanged. A later entry takes the owner stage that the review records for it.

| Discrepancies | Owner stage | Discrepancies | Owner stage |
| --- | --- | --- | --- |
| D01, D02, D03, D17, D18 | 09 (EDS for D01, D02, D18) | D12, D13, D23, D24, D27, D33 | 03 |
| D04, D22 | 01, editorial only | D14, D19 | 08c, 08a |
| D05, D08, D32 | 10 | D15, D16, D28 | 09b |
| D06, D09, D31 | 05 | D20 | 11 |
| D07, D29 | 08a | D21, D26, D30 | 04 |
| D10, D25 | 07 | D11 | 08b |
| D34 | 08d | | |

8. Write `scripts/check_maxon_epos4_ledger.py` shaped like `check_lichuan_ledger.py` `validate_ledger`, but with
   this family's scopes, gates and conflicts (no Lichuan `MODELS`, DEC or Q identifiers). Register negative tests:
   an object from the object list missing, a tampered conflict claim hash, an EDS column filled without an EDS
   source, a write policy without review, a promoted gate without evidence, a scope default copied to another
   scope, a generated undescribed subindex. Registering it in `scripts/verify.py`, `scripts/check_repository.py`
   (`CHECKS`, file lists) and CTest is an S7 edit (canopen_shared 01): first recheck the seam table and Git log;
   if S7 is claimed or landed, extend it or wait; otherwise record the claim (lead, stage, date) in the
   canopen_shared README before the first shared edit.
9. Create `docs/prompts/optional/maxon_epos4_canopen/PROGRESS.md`: one row per stage and block (01, 02, 02b, 03, 04, 05,
   06, 07, 08a, 08b, 08c, 08d, 09, 09b, 10, 11, 12A, 12B) with columns Stage, Software, Inherited gates, Hardware
   evidence and Report; record the promptset identity, `main` and the base commit.
10. Start `docs/maxon_epos4_coverage.md` with one row per common operation of canopen_shared 02 (reads, enable,
    release, mode select, absolute, relative and angle move, finite velocity, homing, each stop kind, fault
    reset, save, restore) plus the native cyclic, torque and configuration groups, each marked documented-only.
    Columns include the operation deadline, the consumed identity by ledger key, its holder and its invalidators
    (canopen_shared 02 "Identity and device evidence" and "Operation admission"). Add one row per excluded
    function with its reason; totals report implemented, documented-only and excluded separately.

## Deliver

- `docs/reference/maxon_epos4_objects.json`, `scripts/check_maxon_epos4_ledger.py` and its registered negative
  tests, `PROGRESS.md`, `docs/maxon_epos4_coverage.md` (documented-only and excluded rows), the deferred-table row
  for EP-G02, updated contrast source records, `docs/reports/maxon_epos4_canopen_01.md` with the canopen_shared 01
  inventory record and the S7 claim or extension.
- No profile code, generated header or console change.

## Acceptance

Every object and subindex of EPFW pp64-67 and every prose-only function has a ledger row with page source, scope,
Backup flag, disposition and owner stage; EDS columns are null and gated on EP-G02; no RW row is writable by
default; every discrepancy of the review is present with its original claims; excluded functions have rows with
reasons. The checker and its negative tests pass and are registered. Because this changes check registration,
verify CI on the exact final commit. No vendor original or extract enters Git (`--check-git-ref INDEX` before and
`HEAD` after the commit). No device API, firmware support or physical evidence is claimed.
