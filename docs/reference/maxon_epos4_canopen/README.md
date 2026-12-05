# maxon EPOS4 CANopen reference pack (family code EP)

Retrieved and reviewed 2026-11-19. This pack supports a future EPOS4 profile; it does not establish
implemented or hardware-qualified support. First target: EPOS4 Compact 50/5 CAN, part 541718
(hardware version 0x6150, latest firmware 0x0180). maxon IDX appears only as a later row.

[SOURCES.json](SOURCES.json) is the inventory: `sources` lists the stored originals with size,
SHA-256 and every retrieval attempt; `derived_artifacts` lists the extracted text; `remote_only` lists
reviewed or unavailable items without a stored file (the EDS, the EPOS Studio installer, superseded or
non-retained downloads). Paths are relative to this directory. Citations use one-based PDF pages.
[review.md](review.md) is the engineering evidence review with the discrepancy list EP-D01 to EP-D27.

**The originals and extracts are not in the repository.** Every file under `vendor/` and `extracted/`
has retention `local_only` in SOURCES.json (owner decision 2026-12-05, see [Rights](#rights)). Git
ignores both folders, so the links below resolve only in a checkout that holds the files. In any other
checkout, download each original from its SOURCES.json `url` and compare its SHA-256 before relying on a
citation. `python scripts/check_promptset.py` verifies the files that are present and accepts absent
ones; with `--check-git-ref` it also rejects any of them stored in Git.

| ID | Local original | Applicability |
|---|---|---|
| EPFW | [EPOS4 Firmware Specification](vendor/maxon_epos4_firmware_specification_rel13740.pdf) | Edition 2026-07, rel13740; all EPOS4, firmware to 0x0181; 310 pages |
| EPCOM | [EPOS4 Communication Guide](vendor/maxon_epos4_communication_guide_rel13604.pdf) | Edition 2026-04, rel13604; CAN, LSS, NMT; 54 pages |
| EPAN | [EPOS4 Application Notes Collection](vendor/maxon_epos4_application_notes_rel13581.pdf) | Edition 2026-05, rel13581; CANopen setup, sequences; 196 pages |
| EPFC | [EPOS4 Feature Chart](vendor/maxon_epos4_feature_chart_rel13574.pdf) | 2026-03, rel13574; all variants and order numbers |
| EPHW | [EPOS4 Module/Compact 50/5 Hardware Reference](vendor/maxon_epos4_module_compact_50_5_hardware_reference_rel12740.pdf) | Edition 2025-01, rel12740; 534130 / 541718 / 628094 |
| EPRN | [EPOS4 Firmware Version Readme](vendor/maxon_epos4_firmware_version_readme_rel13566.pdf) | Edition 2026-03, rel13566; firmware/hardware table and history |
| EPSRN | [EPOS / IDX Setup Release Notes](vendor/maxon_epos_idx_setup_release_notes_rel13728.pdf) | Edition 2026-07, rel13728; EPOS Studio 3.7 Rev 2 |
| EPEDSG | [EDS/ESI export guide](vendor/maxon_epos_eds_esi_export_guide_v1_10.pdf) | 2018-11-28; EDS is not published, export from EPOS Studio |
| EPEDS | [Support article on EDS/ESI export](vendor/maxon_support_epos_idx_eds_export.html) | HTML snapshot; updated 2024-08-29 |
| EPP | [Product page 541718](vendor/maxon_epos4_compact_50_5_can_541718_product.html) | HTML snapshot; part number, document editions |
| IDXFW | [IDX Firmware Specification](vendor/maxon_idx_firmware_specification_rel12948.pdf) | Edition 2025-05, rel12948; IDX 56/70, firmware 0x0180; later row |
| IDXRN | [IDX Firmware Version Readme](vendor/maxon_idx_firmware_version_readme_rel12957.pdf) | Edition 2025-05, rel12957; later row |
| IDXPAGE | [IDX 56 M I/O product page](vendor/maxon_idx56_product_IDX56MABSTPIO558B.html) | Document discovery only; I/O variant, not CANopen evidence |

The `.txt` files under [extracted](extracted) are derived from the PDFs with PyMuPDF 1.27.2 and carry
`=== PDF PAGE N ===` markers. They are not authoritative for tables, formulas or figures; the tables
used in the review were checked on rendered pages.

## Retrieval limits

- All maxon PDFs and pages returned HTTP 200 on 2026-11-19 with browser-like request headers and the
  product page as Referer. A plain browser User-Agent still received HTTP 403 for the product page;
  that error page was not stored.
- **No EDS.** maxon does not publish EPOS4 EDS files; they are exported with EPOS Studio for an exact
  hardware/firmware pair. EPOS Studio ships only in the setup archive, which was neither downloaded
  nor run. The user must export `maxon_motor_EPOS4_0180h_6150h_0000h_0000h.eds` (inferred name) from
  the actual drive or its firmware registration before a profile is implemented.
- Superseded IDX documents and the maxon/zub ros2_canopen note were read but not retained; their
  observed sizes and hashes are in `remote_only`.

## Rights

Every maxon document states "All rights reserved. Any use, in particular reproduction, editing,
translation, and copying, without prior written approval is not permitted". The originals and
extracts are kept for internal engineering review only. They are not covered by the library's
license and are excluded from distributable packages; obtain maxon approval before any public
redistribution. Because this repository is public, they stay out of Git as local-only files; only
this README, [review.md](review.md) and [SOURCES.json](SOURCES.json) are committed. No installer,
firmware or vendor tool was executed.
