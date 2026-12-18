# 02 — Generated tables, native value codecs and operation map

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs the stage 01 ledger and its checks. All work is host work; no fixture is needed.

## Work

1. Write `scripts/generate_maxon_epos4_objects.py` with a `--check` mode that never writes. Outputs:
   `include/MotorControlCAN/profiles/maxon_epos4/Types.h`, `Objects.h`, optional `Catalogue.h` (names and
   EMCY texts; never needed by codecs), `Pdo.h` and `docs/reference/maxon_epos4_generated.md`. Follow
   `generate_lichuan_objects.py` conventions (deterministic output, LF rules added to `.gitattributes` for the
   generated headers). Generate only rows whose review is complete; unreviewed rows stay out with their reason.
2. Data types come from the Firmware Specification names (UNSIGNED8/16/32/64, INTEGER8/16/32, VISIBLE_STRING,
   DOMAIN). Extend `TYPE_CODES` per canopen_shared 01: from the Firmware Specification's data-type column, with
   page and EP-G02 recorded per added entry, until an EDS confirms it (for example UNSIGNED64 of `2100:01`, EPFW
   p128, and `3012:0D`, p163). List each added entry in the report.
3. Generated read and write policy per entry, from the ledger review only. The policy feeds the write preflight
   of the execution contract (encoding, access, hardware row, firmware gate, mode):
   - Never writable: `1F50`, `1F51` (bootloader start, device reset, flash erase; EPFW pp120-123), `1005`
     (range fixed to 0x00000080, p70), `6076` (text forbids writing although RW, p224, EP-D07), `6066` (range 0-0,
     p222, EP-D09), `607B` (only 0, p225).
   - Owner-stage only: `1010`, `1011`, `2000`, `2001` (stage 10); `1003:00` write that clears the history (p69,
     an explicit operation in 03); PDO records (09); option codes `605A`-`605E` (08c, with 04's
     interpretation); `6007`, `1016`, `1017`, `1029` (09); sensor, motor, gear and unit objects (08a).
   - Every upload gets a `read_effect` from the ledger. No document states that an EPOS4 upload is non-changing;
     until the lead records a family read-acceptance decision with its rationale (Lichuan DEC-1 does not
     transfer), uploads are `NOT_REPEATABLE` and SDO reuse markers stay disabled for this binding. Seam S10
     makes that the owner's effective default (`NONE` through the S2 lookup); 02b lands or extends it.
4. Pure native value codecs in the profile, with atomic output and unchanged-output tests:
   - Controlword commands as whole-word constants from EPFW p16 and EPAN pp140-147 (0x0006, 0x0007, 0x000F,
     0x0000, 0x0100, 0x0106, 0x0107, 0x010F halt, 0x000B quick stop,
     0x010B quick stop with bit 8 kept set, 0x0080 after a bit-7-clear word). Which
     word a stop sends, and bit 8 in every mode, follow stage 04's source-state and intent table; mode bits per
     stages 05-07. The codec encodes words; it chooses none.
   - Statusword decoding against the EPOS4 state table (EPFW p15), which requires bit 5 = 0 for Not ready to
     switch on, Switch on disabled, Fault reaction active and Fault. A word matching the generic 004Fh mask but
     not that table decodes to a retained `UNEXPECTED_PATTERN` with its raw value (principles CP-D09). Bit 8 and
     bit 14 are reserved 0 (p216); a set reserved bit is retained raw, never interpreted.
   - Closed option-code enumerations: `605A` {6}, `605B` {0, 1}, `605C` {0, 1}, `605D` {1, 2} (present from
     firmware 0x0180, EPRN p3; EPFW p288), `605E` {0, 1, 2}, `6007` {2, 3}, `1029:01` {0, 1} (pp76, 213, 217-219).
     Any other value rejects before TX.
   - SI unit codes: `60A8` only 0x00B50000 increments; `60A9` 0x00B44700 rpm and the prefixed codes 0xFFB44700 to
     0xFAB44700 (0.1 rpm to 1e-6 rpm); `60AA` only 0x00C00300 rpm/s (pp234-236). Unknown codes decode as raw.
   - PDO communication records: RxPDO subindices 1-2 only, types {1, 255}; TxPDO subindices 1-3 only, types
     {1, 255} encodable for configuration, while type 253 (RTR only, p95) is decoded from read-back records and
     never encoded until an owner RTR service exists (seam S12 covers node guarding only); inhibit time in 100 us
     units;
     COB-ID bit 29 must be 0 and bits 10..0 in 0x181..0x57F, or 0x000 only when bit 31 = 1 (pp82, 94).
     Communication-record and mapping writes happen only in NMT Pre-operational (EPAN p67; stage 09 admits
     them). Mapping entries carry index, subindex and length; at most 12 entries and 8 bytes (p86).
   - EMCY payload: bytes 0-1 code, byte 2 `1001`, bytes 3-7 documented as 0 (p265); non-zero bytes are retained.
5. Create `docs/reference/maxon_epos4_operations.json` (schema 2, Lichuan's keys: `families` with `header`,
   `functions`, `tests`, `console`; `ledger_bindings`; `python_plans`) and `scripts/check_maxon_epos4_operations.py`
   with registered negative tests: unclassified public function, function without a test, console row without a
   route, promoted gate, ledger key not in the ledger. The map references the ledger and copies no device facts.
6. Seam S7, under the claim protocol of the [canopen_shared README](../canopen_shared/README.md): recheck the seam
   table and Git log; if S7 is claimed or landed (stage 01 may have claimed it), extend it or wait; otherwise
   record the claim (lead, stage, date) before the first shared edit. Landing it scopes
   `check_lichuan_operations.py` to common and `lichuan_c` headers with a regression that an unclassified common
   or Lichuan function still fails; the checkers together claim every public header exactly once. Extending it
   adds this family's checker.
7. Package scope, in the commit that adds the first public header: `MOTORCONTROLCAN_SOURCES` (the IDF component
   reuses it), an `install(FILES ...)` rule for `profiles/maxon_epos4/`, and the `test/package_test.py` `HEADERS`
   and exact archive set. `library.json` and `scripts/check_repository.py` `EXPORTS` stay unchanged. Follow prompt
   65's layout: an EPOS4 axis profile or session for the bus package goes into `packaging/bus` with
   `test/bus_package.py`. Prove a codec-only consumer links without `Catalogue.h` strings and that no vendor file
   enters a package.

## Deliver

- The generator and its five outputs, `Types.h`/`Codec` pure functions and their sources under
  `src/profiles/maxon_epos4/`, the operation map and checker.
- `test/maxon_epos4_codec_test.cpp` (literal vectors written from the cited pages, independent of the
  generator), `test/maxon_epos4_generator_test.py` (altered output, missing row, unknown type, promoted gate),
  registered once in CTest and `verify.py`.
- Doxygen for every public declaration; `docs/reference/maxon_epos4_generated.md`; report
  `docs/reports/maxon_epos4_canopen_02.md`.

## Acceptance

`generate_maxon_epos4_objects.py --check`, both checkers and their negative tests pass; codec tests cover every
closed enumeration, every documented unit code, PDO record boundaries (subindex 5 absent; TxPDO types other than
1 and 255 rejected for configuration; 253 decoded from a read-back record only; bit 29 set rejected; identifier
0x000 accepted only with bit 31 = 1), reserved statusword bits, EMCY with non-zero bytes 3-7 and unchanged
outputs on rejection. The Lichuan checker still rejects an unclassified Lichuan function. All public headers build
standalone in C++11 and C++17/no-RTTI consumers. EDS cross-checking stays a documented gated mode (EP-G02), not a
silent pass. Verify CI on the exact final commit (new public headers and check registration). Hardware NOT RUN.
