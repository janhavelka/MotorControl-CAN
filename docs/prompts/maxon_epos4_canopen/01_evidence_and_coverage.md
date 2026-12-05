# 01 — Evidence intake, object ledger and coverage

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. The reference pack exists in the working tree but is not committed (EP-G01). Do not
redownload unchanged originals, run vendor tools or confuse the review with an implemented profile.

## Work

1. Execute [canopen_shared 01](../canopen_shared/01_existing_code_and_tooling.md) for this family: record HEAD,
   dirty state and PROGRESS rows 17, 18, 51, 53, 55, 57, 63, 64, 65, 73, 75 and 77; the MotorControl-RS audit row;
   the FieldCore-node boundary note. Classify every row and name the seams this family needs, with whether another
   family landed each first ([seam table](../canopen_shared/README.md)). Establish the protocol from EPCOM p21,
   p24 and EPFW p13, p61 (CiA 301 V4.2, 305 V3.0, 306 V1.3, 402 V4.0; 11-bit frames only), not from the product name.
   Record EP-D04 (EPAN pp49, 73 say CiA 402 V3.0) as informative only.
2. EP-G01, pack retention. The [family selection](../../audit/2026-11-19_family_selection.md) holds the pack until
   the owner decides whether to keep files fetched with browser-style request headers. While the owner is away, add
   a row to the [deferred table](../README.md#deferred-to-owner-return) ("keep the maxon pack, or download the
   listed files in a browser") and one for EP-G02 ("export the EPOS4 EDS with EPOS Studio for the actual drive
   or its firmware registration; inferred name `maxon_motor_EPOS4_0180h_6150h_0000h_0000h.eds`"), then
   continue host work. When resolved, the lead commits the pack unchanged; a
   browser download must match SOURCES.json sizes and SHA-256, or it becomes a new source row beside the old one.
   Run `python scripts/check_promptset.py --check-git-ref INDEX` before and `--check-git-ref HEAD` after the
   commit. `.gitattributes` already marks `/docs/reference/** -text`; the manifest is found by the checker's
   `docs/reference/*/SOURCES.json` glob. The ledger and anything citing pack files are committed only after this.
3. Reconcile older EPOS4 records: the EP row of [drive_contrasts.md](../../reference/drive_contrasts.md) says the
   Firmware Specification is remote-only with no hash; `docs/reference/multidrive/SOURCES.json` keeps null hashes;
   the [prompt 46 source review](../../audit/PROMPT_46_CONTRAST_SOURCES.md) read SHA-256 `66fe32f1...e64f`, equal
   to the retained EPFW. After EP-G01, point those rows at the retained original. The test-only EPOS4 contrast in
   `test/multidrive_contract_test.cpp` stays test-only; re-cite its pages against the retained file. The profile
   never takes a fixture value as evidence.
4. Reopen on rendered pages every table the ledger encodes: the object list EPFW pp64-67 and object tables
   pp68-260, option codes pp213, 217-219, unit codes pp234-236, PDO records pp82-107, homing methods p232, error
   table pp265-281, firmware history pp287-290 and EPRN pp1-5, DIP tables EPHW pp41-43, variants EPFC pp8-12.
5. Create `docs/reference/maxon_epos4_objects.json`, schema 2 per canopen_shared 02, from the Firmware
   Specification because no EDS exists. Record these adaptations in its `purpose` and the report:
   - `raw_fields` hold the Firmware Specification table fields (Name, Index, Subindex, Data type, Access type,
     Default value, Value range, PDO mapping, Backup) with `source_refs` to the EPFW page. `access_eds`,
     `low_limit_eds`, `high_limit_eds`, `default_eds` and `pdo_mapping_eds` stay null, and `review.gate_ids`
     includes `EP-G02`, until a hashed EDS for the same hardware and firmware is reconciled.
   - `scopes` has one entry per hardware row of the [README](README.md) scope, keyed by order number and
     hardware word, plus firmware rows 0x0170 and 0x0180 for gated objects (`605D`, `607C`, `60B2` in CSV, `1029`,
     `6067`/`6068` in PPM/HMM; EPRN pp3-4). Hardware-specific ranges, defaults and absences (for example EPFW
     pp55, 59, 132-133, 146-147, 194-197, 210-212) are per-scope values, never a family default. Complete the
     Compact 50/5 CAN scope first; other rows may stay `unreviewed` with that disposition stated.
   - Each entry records the Backup flag (EPFW p64), which stage 10 uses for persistence scope, and whether it is
     "only available if the active fieldbus is CANopen" (EPFW pp64-65). EtherCAT-only objects (`1C00`-`1C33`,
     `F000`-`F050`, `2101`) are entries with disposition `excluded_fieldbus`.
6. Cover every object in EPFW pp64-67 and every subindex. Prose-only functions go in `manual_only`: the maxon
   controlword sequences (EPAN pp140-147), Reset Communication before a fault reset for 0x8120/0x8130 (EPFW
   pp276-277), the PDO mapping procedure (pp86, 100), LSS services (EPCOM pp35-40), brake timing (p194),
   standstill waits (pp185-187), automatic bit-rate detection (EPAN p57, p71), auto-tuning through EPOS Studio
   only (p267), the EDS export (EPEDSG p1). Each row gets `owner_prompt` naming this family's stage ID.
7. Enter EP-D01..EP-D27 in `conflicts` with every original claim under the hash guard and the owner stage below.
   None is resolved by this stage. Add **EP-D28**, found while preparing this promptset: EPAN pp144-145 print
   "[1 ms]" as the default of `60C2` in the CSP and CSV tables, while EPFW p241 gives `60C2:01` default 0
   (interpolation off); owner 09b. The lead adds it to the pack review in the same change; extracts and
   originals stay unchanged.

| Discrepancies | Owner stage | Discrepancies | Owner stage |
| --- | --- | --- | --- |
| D01, D02, D03, D17, D18 | 09 (EDS for D01, D02, D18) | D12, D13, D23, D24, D27 | 03 |
| D04, D22 | 01, editorial only | D14, D19 | 08c, 08a |
| D05, D08 | 10 | D15, D16, D28 | 09b |
| D06, D09 | 05 | D20 | 11 |
| D07 | 08a | D21, D26 | 04 |
| D10, D25 | 07 | D11 | 08b |

8. Write `scripts/check_maxon_epos4_ledger.py` shaped like `check_lichuan_ledger.py` `validate_ledger`, but with
   this family's scopes, gates and conflicts (no Lichuan `MODELS`, DEC or Q identifiers). Register negative tests:
   an object from the object list missing, a tampered conflict claim hash, an EDS column filled without an EDS
   source, a write policy without review, a promoted gate without evidence, a scope default copied to another
   scope. Register it in `scripts/verify.py`, `scripts/check_repository.py` (`CHECKS`, file lists) and CTest.
9. Create `docs/prompts/maxon_epos4_canopen/PROGRESS.md`: one row per stage and block (01, 02, 02b, 03, 04, 05,
   06, 07, 08a, 08b, 08c, 08d, 09, 09b, 10, 11, 12A, 12B) with columns Stage, Software, Inherited gates, Hardware
   evidence and Report; record the promptset identity, `main` and the base commit.
10. Start `docs/maxon_epos4_coverage.md` with one row per common operation of canopen_shared 02 (reads, enable,
    release, mode select, absolute, relative and angle move, finite velocity, homing, each stop kind, fault
    reset, save, restore) plus the native cyclic, torque and configuration groups, each marked documented-only.

## Deliver

- `docs/reference/maxon_epos4_objects.json`, `scripts/check_maxon_epos4_ledger.py` and its registered negative
  test, `PROGRESS.md`, `docs/maxon_epos4_coverage.md` (documented-only rows), the deferred-table row for EP-G01
  and EP-G02, updated contrast source records, `docs/reports/maxon_epos4_01.md` with the canopen_shared 01
  inventory record.
- No profile code, generated header or console change.

## Acceptance

Every object and subindex of EPFW pp64-67 and every prose-only function has a ledger row with page source, scope,
Backup flag, disposition and owner stage; EDS columns are null and gated on EP-G02; no RW row is writable by
default; EP-D01..EP-D28 are present with their original claims. The checker and its negative tests pass and are
registered. Because this changes check registration, verify CI on the exact final commit. Nothing is committed
that cites uncommitted pack files: if EP-G01 is open, the stage is BLOCKED for commit with the work and checks
reported, and independent inventory findings are still reported. No device API, firmware support or physical
evidence is claimed.
