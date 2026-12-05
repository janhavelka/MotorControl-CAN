# 02b — Profile registration and console family

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Apply the [profile integration contract](../canopen_shared/02_profile_integration_contract.md)
after 02's checks pass: land seams S1, S2, S3 (mechanism) and S6 if no family has, otherwise extend them (S7
landed or was extended in 02). Commit tooling, core/profile and application/console changes separately, each
tested.

## Work

1. Reread the canopen_shared 01 record from stage 01 against the current HEAD; record deltas. Read the current
   `src/Discovery.cpp`, `Endpoint.h`, `SdoClient`, `CanBusOwner`, `ProbeConsole.cpp`, `ProbeConsoleText.h`,
   `scripts/console_jsonl.py` and their tests; do not apply line numbers from older reports.
2. Seam S1: append `Manufacturer::MAXON` and `DriveProfile::MAXON_EPOS4` and one finite inventory row with
   `profileId` `maxon_epos4`. `DiscoveryCapabilities.nonChanging`, `exactModel` and `firmware` stay false. Node
   bounds 1..127 from `2000` (EPFW p124); record that DIP switches set 1..31 and override `2000` (EPHW pp41-43),
   that the factory DIP setting is node 1 with automatic bit-rate detection, and that node 255 (unconfigured, the
   `2000` default) stays in initialization answering only LSS (EPFW p124; EPCOM p32, p35). No node or bit rate is
   assumed for a binding; the application declares both.
3. Seam S2: an explicit relation from `Endpoint.profile` to `DriveProfile`. Every EPOS4 preparation and every
   Lichuan preparation refuses a binding of the other profile before touching output or yielding work. Test both
   directions, unknown values, unchanged outputs and that no frame is sent.
4. Seam S3 mechanism: replace the hard-coded `SdoClient::validBestEffortStop` shape (`6040:00=000B`, Lichuan
   DEC-2) with a per-profile reviewed table. Lichuan keeps its shape and tests unchanged. The EPOS4 entry is empty
   until stage 04 reviews its shape, so an EPOS4 best-effort stop request refuses before TX in this stage.
5. Real probe: an explicit upload of `1000:00` through the public API, application, console and fake server.
   A reply of 0x00020192 (EPFW p68) is published raw with "CiA 402 device type"; it does not identify maxon, a
   model or firmware. Its `read_effect` and retry class come from the ledger (02 item 3); the probe is never
   repeated automatically. A checked abort is `PROTOCOL_REJECTED` with the full `abortCode`, including maxon
   codes above 0x0F000000 such as 0x0F00FFC0 "wrong NMT state" (EPFW p285; EPCOM p47).
6. Fake server `test/support/MaxonEpos4Drive.h`, labelled synthetic, built from documented frames only: boot-up
   0x700+ID with data 0x00 (EPAN p58); heartbeat states 0x00, 0x04, 0x05, 0x7F (EPAN p71); SDO server
   0x600+ID/0x580+ID (EPFW p81); expedited replies; aborts 0x06020000 and 0x06090030 (p225); the segmented upload
   of `1008` "EPOS4" (five bytes, p70) through CANopenNode behind `SdoClient`; no PDO unless a test maps one.
7. Seam S6: the JSONL `profile` field names the admitted operation's `profileId`; `scripts/console_jsonl.py`
   accepts `maxon_epos4` only for EPOS4 records. One `commands[]` entry `epos4` in
   `examples/common/ProbeConsole.cpp`, parser and formatter in `examples/common/MaxonEpos4Console.{h,cpp}`,
   route `epos4 probe NODE`. Existing top-level verbs keep their Lichuan meaning; no selected-profile mode.
   `profile list`, `caps` and `help` derive from the inventory and claim no detection. `nmt`, `heartbeat`,
   `network` and `sync` stay refused for an EPOS4 binding until stage 09 admits them.
8. Owner integration through the real `CanBusOwner`, `SdoClient` and fake server: checked abort versus malformed
   reply, timeout and a late identical reply, stale binding generation, retained results and release, cancel that
   is not a stop, an urgent Lichuan stop admitted under EPOS4 queue pressure, no replay after a lost reply,
   heartbeat and EMCY dispatch continuing during an EPOS4 SDO transfer.
9. Multi-profile: one fake interface carries a Lichuan axis and an EPOS4 axis under one owner. Reservations
   conflict on the same bus and node whatever the profile label; caches, results and generations stay separate;
   `test/multidrive_contract_test.cpp` still passes unchanged.
10. Package and consumers: `MOTORCONTROLCAN_SOURCES`, an `install(FILES ...)` rule for `profiles/maxon_epos4/`,
    `test/package_test.py` headers and archive set, `library.json` export, the export list in
    `scripts/check_repository.py`; C++11 consumers of core only, Lichuan only, EPOS4 only and both. No
    profile-selection build option; catalogue strings stay optional. Update native, Arduino and IDF source lists
    together and measure RAM/flash changes of the shared application.

## Deliver

- The inventory row and guards, the S3 table, the probe API and its console route, `MaxonEpos4Console.{h,cpp}`,
  `test/support/MaxonEpos4Drive.h`, `test/maxon_epos4_discovery_test.cpp`, `test/maxon_epos4_owner_test.cpp`,
  `test/maxon_epos4_app_test.cpp`, Python profile validation and its test, package entries.
- Documentation with the code: README scope ("compiled candidate, hardware-untested"), CHANGELOG `Unreleased`,
  `docs/maxon_epos4_coverage.md` linked from `docs/coverage.md` and `docs/profile_contract.md`,
  `docs/api_cli_mapping.md`, `docs/cli_contract.md`, `docs/source_map.md`, backlog and roadmap; the seam table
  in the [canopen_shared README](../canopen_shared/README.md) updated for each seam landed or extended.
- Report `maxon_epos4_02b.md` and the PROGRESS row.

## Acceptance

The probe runs through the real owner, `SdoClient` and fake server; foreign-profile refusals send nothing in both
directions; JSONL records carry the admitted profile; Lichuan wire output and tests are unchanged; the EPOS4
best-effort stop refuses before TX; checker negative tests still fail as intended; all consumers build in C++11.
`python scripts/verify.py --mode quick` and `--mode full`, the firmware builds of the contract and the family
checks pass, and CI passes on the exact final pushed commit. Host tests establish no hardware qualification;
hardware NOT RUN.
